/*======================================================================
 * Search
 *
 * Find optimal path using alpha beta pruning.
 * Incorporates a transposition table, asp windows, iterative deepening,
 * and a quiet search.
 *======================================================================*/
// input parameters for iterative_ab_search()
typedef struct {
    Position pos;
    History hist;
} Search_Args;

static const int INF = 999999;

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
	VALIDATE(pos);

	GLOBAL.STATS.nodes++;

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
	const TT_Entry* tt = query_tt(pos->hash);
	if (tt) {
		// insert best move at front of list
		// there will be a repeat move, but the cost should be low as the move could be
		// in the tt table when it is encountered again
		Move ttmove           = tt->best_move;
		move_list[move_count] = ttmove;
		move_count += !!ttmove;

		if (tt->depth >= depth) {
			TTNode_Type nt = tt->node_type;
			int score      = tt->score;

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
        if (GLOBAL.HALT) return alpha;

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
			tt_add(pos->hash, CUT_NODE, depth, score, move_list[i]);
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

	if (best_move)  tt_add(pos->hash, PV_NODE, depth, alpha, *best_move);
	else		    tt_add(pos->hash, ALL_NODE, depth, alpha, (Move)0);

	return alpha;
}

// launch an iteratively deepening alpha beta search of position to depth
void iterative_ab_search(void) {
	const int ASP_WIN  = 30;
	int d              = 1;
	int alpha          = -INF;
	int beta           = INF;

    // get copy of current position
    if (lock_position()) {
        GLOBAL.SEARCHING = 0;
        return;
    }
    Position pos = GLOBAL.pos;
    if (unlock_position()) {
        GLOBAL.SEARCHING = 0;
        return;
    }

    // get copy of current history
    if (lock_history()) {
        GLOBAL.SEARCHING = 0;
        return;
    }
    History hist = GLOBAL.hist;
    if (unlock_history()) {
        GLOBAL.SEARCHING = 0;
        return;
    }

    // reset search stats (atomics)
	GLOBAL.STATS.score = 0;
	GLOBAL.STATS.nodes = 0;
	GLOBAL.STATS.depth = d;

	while (!GLOBAL.HALT) {
		PV_Line pvline = {0};
		History h = hist;

		int score = ab_nega(&pos, d, alpha, beta, &pvline, &h);

		// checkmate!
		if (score == INF || score == -INF) {
			GLOBAL.STATS.score = score;
			lock_pv();
			GLOBAL.STATS.pv = pvline;
			unlock_pv();
			break;
		}

		// adjust asp window
		if (score <= alpha) {
			alpha -= ASP_WIN;
		} else if (score >= beta) {
			beta += ASP_WIN;
		} else {
			GLOBAL.STATS.score = score;
			lock_pv();
			GLOBAL.STATS.pv = pvline;
			unlock_pv();

            // go to next depth if search is not over
            if (!GLOBAL.HALT) {
                GLOBAL.STATS.depth = ++d;
                alpha = score - ASP_WIN;
                beta  = score + ASP_WIN;
            }

		}
	}
	GLOBAL.SEARCHING = 0;
}
