/*======================================================================
 * Search
 *
 * find optimal path using alpha beta pruning
 * uses a transposition table, asp windows, iterative deepening,
 * 	and quiet search
 *======================================================================*/
#define MAX_HALFMOVES 100	// max halfmoves before position is a draw
static const int INF = 999999;

// records position history for drawa by repetition checking
typedef struct {
	U64 positions[MAX_HALFMOVES];
	int num_positions;
} History;

// recursively look for a position with no captures or promotions, then evaluate
static int quiesce(
		const Position* pos, 
		int alpha, 
		int beta) {

	ASSERT(pos);

	// get starting eval and assume there is a move
	// that does not make the position worse allowing early cutoffs
	int stand_pat = eval(pos);
	if (stand_pat >= beta) return stand_pat;
	if (stand_pat > alpha) alpha = stand_pat;

	Move move_list[MOVE_LIST_SIZE];
	int move_count = gen_pseudo_tactical_moves(move_list, pos);

	// make and evaluate tactical moves
	for (int i = 0; i < move_count; i++) {
		Position copy_pos = *pos;
		if (make_move(&copy_pos, move_list[i])) continue;

		int score = -quiesce(&copy_pos, -beta, -alpha);

		if (score >= beta) return score;
		if (score > alpha) alpha = score;
		if (score > stand_pat) stand_pat = score;
	}
	return stand_pat;
}

// recursive implementation of alpha beta pruning using negamax framework
static int ab_nega(
		const Position* pos, 
		int depth, 
		int alpha, 
		int beta, 
		PV_Line* pv,
		History* hist) {

	ASSERT(pv);

	if (GLOBAL.HALT)
		return alpha;
	
	int legal_move_found = 0;
	const Move* best_move = NULL;

	// check for draw by repetition
	int halfmoves = (int)get_halfmoves(pos);
	int hcount = hist->num_positions;
	for (int i = hcount - 4; i >= 0 && hcount - i <= halfmoves; i-=2) {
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
		Move ttmove = tt->best_move;
		move_list[move_count] = ttmove;
		move_count += !!ttmove;

		if (tt->depth >= depth) {
			TTNode_Type nt = tt->node_type;
			int score = tt->score;

			// cut or improve alpha
			switch (nt) {
				case CUT_NODE: 
					pv->moves[0] = ttmove;
					pv->num_moves = 1;
					if (score >= beta) {
						return score; 
					}
					alpha = score;
					// cut node best move will be first in list
					best_move = move_list;
					break;

				case PV_NODE: 
					pv->moves[0] = ttmove;
					pv->num_moves = 1;
					return score; 
					break;

				case ALL_NODE: 
					if (score <= alpha) {
						return alpha; 
					}
					break;
			}
		}
	}

	// evaluate at depth == 0
	if (!depth) return quiesce(pos, alpha, beta);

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

		// check bounds, update pvline
		if (score > alpha) {
			best_move = move_list + i;
			alpha = score;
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
		int side = pos->side_to_move;
		Piece_Type kpt = WK + COLOR_OFFSET * side;
		int king_square = get_ls1b(pos->piece_boards[kpt]);

		if (!is_square_attacked(pos, king_square, side ^ 1u)) {
			return 0;
		}
		return -INF;
	}

	// check 50 move draw
	// checkmate needs to be checked first
	if (halfmoves >= MAX_HALFMOVES) {
		pv->num_moves = 0;
		return 0;
	}

	if (best_move)  tt_add(pos->hash, PV_NODE, depth, alpha, *best_move);
	else		tt_add(pos->hash, ALL_NODE, depth, alpha, 0);

	return alpha;
}

/*
// launch an alpha beta search of position to supplied depth
static Search_Result ab_search(
		const Position* position, 
		int depth, 
		int alpha, 
		int beta) {

	ASSERT(position);
	ASSERT(depth);

	PV_Line pvline = {0};
	Search_Result sr = {0};
	History hist = {0};

	sr.eval = ab_nega(position, depth, alpha, beta, &pvline, &hist);

	sr.pv = pvline;
	return sr;
}
*/

// launch an iteratively deepening alpha beta search of position to depth
void iterative_ab_search(void) {
	GLOBAL.SEARCHING = 1;
	GLOBAL.sr = (Search_Result){0};

	const int ASP_WIN = 20;
	int alpha = -INF;
	int beta = INF;
	int d = 1;

	while (!GLOBAL.HALT) {
		PV_Line pvline = {0};
		Search_Result sr = {0};
		History hist = {0};

		sr.eval = ab_nega(&GLOBAL.pos, d, alpha, beta, &pvline, &hist);
		sr.pv = pvline;

		// checkmate!
		if (sr.eval == INF || sr.eval == -INF)
			return;

		// adjust asp window
		if (sr.eval <= alpha) {
			alpha -= ASP_WIN;
		} else if (sr.eval >= beta) {
			beta += ASP_WIN;
		} else {
			alpha = sr.eval - ASP_WIN;
			beta = sr.eval + ASP_WIN;
			d++;
			// store search result
			GLOBAL.sr = sr;
		}
	}
	GLOBAL.SEARCHING = 0;
}

/*
// launch an iteratively deepening alpha beta search of position to depth
Search_Result iterative_ab_search(const Position* position, int depth) {
	ASSERT(position);
	ASSERT(depth);

	Search_Result sr = {0};
	const int ASP_WIN = 20;

	int base = 0;
	int alpha_win = -ASP_WIN;
	int beta_win = ASP_WIN;

	sr = ab_search(position, 1, -INF, INF);

	// return checkmate
	if (sr.eval == INF || sr.eval == -INF)
		return sr;

	// set asp window
	base = sr.eval;

	for (int d = 1; d < depth;){
		sr = ab_search(position, d + 1, base + alpha_win, base + beta_win);

		// return checkmate
		if (sr.eval == INF || sr.eval == -INF)
			return sr;

		// adjust asp window
		if (sr.eval <= base + alpha_win) {
			alpha_win *= 2;
		} else if (sr.eval >= base + beta_win) {
			beta_win *= 2;
		} else {
			base = sr.eval;
			alpha_win = -ASP_WIN;
			beta_win = ASP_WIN;
			d++;
		}
	}
	return sr;
}
*/


