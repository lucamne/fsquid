/*======================================================================
 * Search
 *
 * Find optimal path using alpha beta pruning.
 * Incorporates a transposition table, asp windows, iterative deepening,
 * and a quiet search.
 *======================================================================*/
static const int INF = 999999;
static long long NODES = 0;

// transposition table shared between all search threads
// TODO will need locking mechanism once multiple threads are searching
static TTable SHARED_TT;

// external search controls used to direct the control plane
// accessed only by "main()" and "search_control_plane()"
struct {
    atomic_uchar GO;                   // signal start search
    atomic_uchar STOP;                 // signal stop search
    atomic_uchar READY;                // engine is ready to start searching
    atomic_uchar ERROR;                // tell main thread there was an error
    atomic_uchar TIMED;                // run a timed search
    atomic_llong STOPTIME;             // timed search duration
} EXTERN_CONTROLS;

// internal search controls used to direct search threads
// accessed only by "search_control_plane()" and search functions
struct {
    atomic_uchar GO;                   // signal to start search
    atomic_uchar STOP;                 // signal to stop search
    atomic_uchar READY;                // thread is ready to start searching
} INTERN_CONTROLS;

// principle search variation
#define MAX_PV_LINE 50
typedef struct {
	int num_moves;
	Move moves[MAX_PV_LINE];
} PV_Line;

// recursively look for a position with no captures or promotions
// return evaluation of the quiet position in centipawns
static int quiesce(const Position* pos, int alpha, int beta) {
	VALIDATE(pos);

	// get starting eval and assume there is a move
	// that does not make the position worse allowing early cutoffs
	int stand_pat = psq_eval(pos);
	if (stand_pat >= beta) return stand_pat;
	if (stand_pat > alpha) alpha = stand_pat;

	Move move_list[MOVE_LIST_SIZE];
	int move_count = gen_pseudo_tactical_moves(move_list, pos);

	// make and evaluate tactical moves
	for (int i = 0; i < move_count; i++) {
		Position copy_pos = *pos;
		if (make_move(&copy_pos, move_list[i])) continue;

		int score = -quiesce(&copy_pos, -beta, -alpha);
		if (score >= beta)     return score;
		if (score > alpha)     alpha = score;
		if (score > stand_pat) stand_pat = score;
	}
	return stand_pat;
}

// recursive implementation of alpha beta pruning using negamax framework
// update GLOBAL stats
// populate pv with principle variation
static int ab_nega(const Position* pos, 
		           int depth, 
		           int alpha, 
		           int beta, 
		           PV_Line* pv,
		           History* hist) {
	ASSERT(pv);
    ASSERT(hist);
	VALIDATE(pos);

	NODES++;

	int legal_move_found  = 0;
	const Move* best_move = NULL;

	// check for draw by repetition
	int halfmoves = pos->halfmoves;
	int hcount    = hist->num_positions;
	for (int i = hcount - 4; i >= 0 && hcount - i <= halfmoves; i -= 2) {
		if (hist->positions[i] == pos->hash) return 0;
	}

	// add current position to history
	hist->positions[hcount] = pos->hash;
	hcount = ++hist->num_positions;

	Move move_list[MOVE_LIST_SIZE];
	int move_count = 0;

	// query tt table to update bounds, score, first move
	const TT_Entry* tte = query_tt(&SHARED_TT, pos->hash);
	if (tte) {
		// insert best move at front of list
		// there will be a repeat move, but the cost should be low as the move could be
		// in the tt table when it is encountered again
		Move ttmove           = tte->best_move;
		move_list[move_count] = ttmove;
		move_count += !!ttmove;

		if (tte->depth >= depth) {
			TTNode_Type nt = tte->node_type;
			int score      = tte->score;

			// cut or improve alpha
			switch (nt) {
				case CUT_NODE: 
					pv->moves[0]  = ttmove;
					pv->num_moves = 1;
					if (score >= beta) return score; 
					alpha = score;
					// cut node best move will be first in list
					best_move = move_list;
					break;

				case PV_NODE: 
					pv->moves[0]  = ttmove;
					pv->num_moves = 1;
					return score; 
					break;

				case ALL_NODE: 
					if (score <= alpha) return alpha; 
					break;
			}
		}
	}
	// evaluate at depth == 0 
	// do a cheap eval first and then more expensive if needed
	if (!depth) {
		int qscore = quiesce(pos, alpha - LZY_EVAL_WIN, beta + LZY_EVAL_WIN);
		if (qscore > alpha - LZY_EVAL_WIN && qscore < beta + LZY_EVAL_WIN) {
			qscore += king_safety(pos);
			qscore += mob_score(pos);
		}
		return qscore;
	}

	// probable draw if 100 moves with no captures or pawn advances
	// need to check that position is not mate first
	int fifty_move_draw = (halfmoves >= MAX_HALFMOVES);

	// search moves
	move_count += gen_pseudo_moves(move_list + move_count, pos);
	for (int i = 0; i < move_count; i++) {
		Position copy_pos = *pos;
		if (make_move(&copy_pos, move_list[i])) continue;

		// legal move found
		legal_move_found = 1;
		if (fifty_move_draw) {
			pv->num_moves = 0;
			return 0;
		}

		// search next move
		PV_Line line = {0};
		int score = -ab_nega(&copy_pos, depth - 1, -beta, -alpha, &line, hist);

		// reset history
		hist->num_positions = hcount;

        // check halt signal
        if (INTERN_CONTROLS.STOP) return alpha;

		// check bounds, update pvline
		if (score > alpha) {
			best_move    = move_list + i;
			alpha        = score;
			pv->moves[0] = move_list[i];
			memcpy(pv->moves + 1, line.moves, line.num_moves * sizeof(Move));
			pv->num_moves = line.num_moves + 1;
		}
		// beta cutoff
		if (score >= beta) {
			tt_add(&SHARED_TT, pos->hash, CUT_NODE, depth, score, move_list[i]);
			return score;
		}
	}

	// stalemate if king is not attacked, otherwise checkmate
	if (!legal_move_found) {
		int side        = pos->side_to_move;
		Piece_Type kpt  = WK + COLOR_OFFSET * side;
		int king_square = get_ls1b(pos->piece_boards[kpt]);

		if (!is_square_attacked(pos, king_square, side ^ 1u))
			return 0;
		return -INF;
	}

	// check 50 move draw
	// checkmate needs to be checked first
	if (halfmoves >= MAX_HALFMOVES) {
		pv->num_moves = 0;
		return 0;
	}

	if (best_move)  tt_add(&SHARED_TT, pos->hash, PV_NODE, depth, alpha, *best_move);
	else		    tt_add(&SHARED_TT, pos->hash, ALL_NODE, depth, alpha, (Move)0);

	return alpha;
}

// launch an iteratively deepening alpha beta search of position
// print search info to stdout
void iterative_ab_search(void) {
    while (1) {
        // send ready signal to control plane
        INTERN_CONTROLS.READY = 1;

        // wait for start signal
        while (!INTERN_CONTROLS.GO) thrd_yield();

        // reset signals, control plane is waiting for ready to go low
        INTERN_CONTROLS.GO    = 0;
        INTERN_CONTROLS.STOP  = 0;
        INTERN_CONTROLS.READY = 0;

        // grab global data 
        lock_global_storage();
        Position pos = GLOBAL_STORAGE.position;
        History hist = GLOBAL_STORAGE.history;
        unlock_global_storage();

        // search metrics
        NODES = 0;
        long long start_ms = get_time_ms();
        PV_Line pv = {0};
        int last_score = 0;

        // alpha beta params
        const int ASP_WIN  = 30;
        int d              = 1;
        int alpha          = -INF;
        int beta           = INF;

        while (!INTERN_CONTROLS.STOP) {
            PV_Line pvline = {0};
            History h = hist;

            int score = ab_nega(&pos, d, alpha, beta, &pvline, &h);

            long long elapsed_ms = get_time_ms() - start_ms;
            if (!elapsed_ms) elapsed_ms = 1;

            // checkmate!
            if (score == INF || score == -INF) {
                pv = pvline;
                break;
            }

            // print info and adjust asp windows
            if (score <= alpha) {
                if (d > 6)
                    printf("info depth %i score upperbound %i\n", d, score);

                alpha -= ASP_WIN;
                if (last_score > score) last_score = score;
            }
            else if (score >= beta) {
                if (d > 6)
                    printf("info depth %i score lowerbound %i\n", d, score);

                beta += ASP_WIN;
                if (last_score < score) last_score = score;
            }
            else {
                if (d > 6) {
                    printf("info depth %i score cp %i nodes %lli time %lli nps %lli ", 
                            d, score, NODES, elapsed_ms, NODES * MS_PER_SEC / elapsed_ms);
                    printf("pv ");
                    for (int i = 0; i < pvline.num_moves; i++) {
                        AMove am;
                        move_to_amove(am, pvline.moves[i]);
                        printf("%s ", am);
                    }
                    printf("\n");
                }

                // store principle variation and score
                pv = pvline;
                last_score = score;

                // update search window
                alpha = score - ASP_WIN;
                beta  = score + ASP_WIN;
                d++;
            }
        }

        // final info dump
        long long elapsed_ms = get_time_ms() - start_ms;
        if (!elapsed_ms) elapsed_ms = 1;
        printf("info depth %i score cp %i nodes %lli time %lli nps %lli ", 
                d - 1, last_score, NODES, elapsed_ms, NODES * MS_PER_SEC / elapsed_ms);

        printf("pv ");
        for (int i = 0; i < pv.num_moves; i++) {
            AMove am;
            move_to_amove(am, pv.moves[i]);
            printf("%s ", am);
        }
        printf("\n");

        if (pv.num_moves) {
            AMove am;
            move_to_amove(am, pv.moves[0]);
            printf("bestmove %s\n", am);
        } else {
            printf("bestmove 0000\n");
        }
    }
}

// dispatch and control search threads
// spawned by main() and should run for the duration of the program
static void search_control_plane(void) {
    // setup transposition table
    if (init_tt(&SHARED_TT, 75000000)) {
        EXTERN_CONTROLS.ERROR = 1;
        return;
    }

    // init internal controls
    INTERN_CONTROLS.GO    = 0;
    INTERN_CONTROLS.STOP  = 0;
    INTERN_CONTROLS.READY = 0;

    // start main search thread
    thrd_t main_search_thrd;
    int o = thrd_create(&main_search_thrd, (thrd_start_t)iterative_ab_search, NULL);
    if (o != thrd_success) {
        EXTERN_CONTROLS.ERROR = 1;
        return;
    }

    while (1) {
        // signal engine ready 
        EXTERN_CONTROLS.READY = 1;

        // wait for start signal
        while (!EXTERN_CONTROLS.GO) thrd_yield();

        // reset signals
        // main thread is waiting on ready to go low
        EXTERN_CONTROLS.STOP  = 0;
        EXTERN_CONTROLS.GO    = 0;
        EXTERN_CONTROLS.READY = 0;

        // wait for ready then send go signal 
        // wait for ready signal to shut off
        while (!INTERN_CONTROLS.READY);
        INTERN_CONTROLS.GO = 1;
        while (INTERN_CONTROLS.READY);

        // wait for main thread to send stop signal or for time to expire
        long long ms = get_time_ms();
        long long samp_ms = ms;
        long long start_ms = ms;
        while (!EXTERN_CONTROLS.STOP && 
                (!EXTERN_CONTROLS.TIMED || ms < EXTERN_CONTROLS.STOPTIME)) {

            // periodically print some search info
            if (ms - samp_ms >= 1000) {
                samp_ms = ms;
                long long elapsed_ms = ms - start_ms;
                if (!elapsed_ms) elapsed_ms = 1;

                printf( "info time %lli nodes %lli nps %lli\n", 
                        elapsed_ms, NODES, NODES * 1000 / elapsed_ms);
            }

            thrd_yield();
            ms = get_time_ms();
        }

        // send stop signal, search thread will reset signal 
        INTERN_CONTROLS.STOP = 1;
    }
}
