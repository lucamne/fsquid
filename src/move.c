/*======================================================================
 * Move
 *
 * Provides move generation, move making, and move counting functions.
 * Operates primarily on Move(U32) data type which is defined in "engine.c"
 *======================================================================*/
#include <string.h>

#define MOVE_LIST_SIZE 256
#define NUM_SLIDING_TYPES_PER_SIDE 3

// castle field constants
#define NO_CASTLE_TYPE 0u
#define WK_CASTLE_TYPE 0b1u
#define WQ_CASTLE_TYPE 0b10u
#define BK_CASTLE_TYPE 0b100u
#define BQ_CASTLE_TYPE 0b1000u

// Move bitfield constants
#define MOVE_SRC_SHIFT               0
#define MOVE_DEST_SHIFT              6
#define MOVE_SRC_PT_SHIFT            12
#define MOVE_IS_CAP_SHIFT            16
#define MOVE_CAP_PT_SHIFT            17
#define MOVE_IS_PROMO_SHIFT          21
#define MOVE_PROMO_PT_SHIFT          22
#define MOVE_CASTLE_TYPE_SHIFT       26
#define MOVE_NEED_SAFETY_CHECK_SHIFT 30
static const U32 MOVE_SRC               = 0x3fu << MOVE_SRC_SHIFT;
static const U32 MOVE_DEST              = 0x3fu << MOVE_DEST_SHIFT;
static const U32 MOVE_SRC_PT            = 0xfu << MOVE_SRC_PT_SHIFT;
static const U32 MOVE_IS_CAP            = 0x1u << MOVE_IS_CAP_SHIFT;
static const U32 MOVE_CAP_PT            = 0xfu << MOVE_CAP_PT_SHIFT;
static const U32 MOVE_IS_PROMO          = 0x1u << MOVE_IS_PROMO_SHIFT;
static const U32 MOVE_PROMO_PT          = 0xfu << MOVE_PROMO_PT_SHIFT;
static const U32 MOVE_CASTLE_TYPE       = 0xfu << MOVE_CASTLE_TYPE_SHIFT;
static const U32 MOVE_NEED_SAFETY_CHECK = 0x1u << MOVE_NEED_SAFETY_CHECK_SHIFT;

// indexed by square, & the output of updater[src] and updater[dest] to
// position->state_field to update castle rights
static const unsigned int castle_rights_updater[NUM_SQUARES] = {
	~0x2u, ~0x0u, ~0x0u, ~0x0u, ~0x3u, ~0x0u, ~0x0u, ~0x1u, 
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u, ~0x0u,
	~0x8u, ~0x0u, ~0x0u, ~0x0u, ~0xcu, ~0x0u, ~0x0u, ~0x4u};

// passed to pack_move to generate a Move bitfield
typedef struct {
	int src;                       // source square
	int dest;                      // destination square
	Piece_Type src_pt;             // source piece type
	int is_cap;                    // is this a capture
	Piece_Type cap_pt;             // capture piece type
	int is_promo;                  // is this a promo
	Piece_Type promo_pt;           // promotion piece type
	unsigned int castle_type;      // castle move type
	int need_safety_check;         // is king safety check required
} Unpacked_Move;

typedef U32 Move;                  // internal move encoding
// bits   | data
// ------------------------------
// 0-5    = source square
// 6-11	  = destination square
// 12-15  = source piece type
// 16     = is a capture
// 17-20  = captured piece type
// 21     = is a promotion
// 22-25  = promotion piece type
// 26-29  = castle type
// 30     = need safety check

typedef char AMove[6];             // move in long algebraic notation

// used in ASSERT calls
static int is_valid_castle_type(unsigned int castle_type) {
	return castle_type == NO_CASTLE_TYPE || 
		   castle_type == WK_CASTLE_TYPE || 
		   castle_type == WQ_CASTLE_TYPE || 
		   castle_type == BK_CASTLE_TYPE || 
		   castle_type == BQ_CASTLE_TYPE;
}


/*======================================================================
 * Move Bitfield 
 *
 * Operations for manipulating the Move bitfield and Unpacked_Move struct.
 *======================================================================*/
static U32 get_move_src(Move m) {
	return (m & MOVE_SRC) >> MOVE_SRC_SHIFT;
}

static U32 get_move_dest(Move m) {
	return (m & MOVE_DEST) >> MOVE_DEST_SHIFT;
}

static U32 get_move_src_pt(Move m) {
	return (m & MOVE_SRC_PT) >> MOVE_SRC_PT_SHIFT;
}

static U32 get_move_promo_pt(Move m) {
	return (m & MOVE_PROMO_PT) >> MOVE_PROMO_PT_SHIFT;
}

static U32 get_move_is_promo(Move m) {
	return !!(m & MOVE_IS_PROMO);
}

static U32 get_move_is_capture(Move m) {
	return !!(m & MOVE_IS_CAP);
}

static U32 get_move_cap_pt(Move m) {
	return (m & MOVE_CAP_PT) >> MOVE_CAP_PT_SHIFT;
}

static U32 get_move_need_safety_check(Move m) {
	return (m & MOVE_NEED_SAFETY_CHECK) >> MOVE_NEED_SAFETY_CHECK_SHIFT;
}

static U32 get_move_castle_type(Move m) {
	return (m & MOVE_CASTLE_TYPE) >> MOVE_CASTLE_TYPE_SHIFT;
}

static void set_move_src(Move* m, int square) {
	ASSERT(m);
	ASSERT(is_valid_square(square));
	*m = (*m & ~MOVE_SRC) | ((U32)square << MOVE_SRC_SHIFT);
}

static void set_move_dest(Move* m, int square) {
	ASSERT(m);
	ASSERT(is_valid_square(square));
	*m = (*m & ~MOVE_DEST) | ((U32)square << MOVE_DEST_SHIFT);
}

static void set_move_src_pt(Move* m, Piece_Type pt) {
	ASSERT(m);
	ASSERT(is_valid_pt(pt));
	*m = (*m & ~MOVE_SRC_PT) | ((U32)pt << MOVE_SRC_PT_SHIFT);
}

static void set_move_is_capture_value(Move* m, int v) {
	ASSERT(m);
	ASSERT(v == 0 || v == 1);
	*m |= (U32)v << MOVE_IS_CAP_SHIFT;
}

static void set_move_cap_pt(Move* m, Piece_Type pt) {
	ASSERT(m);
	ASSERT(is_valid_pt(pt));
	*m = (*m & ~MOVE_CAP_PT) | ((U32)pt << MOVE_CAP_PT_SHIFT);
}

static void set_move_is_promo_value(Move* m, int v) {
	ASSERT(m);
	ASSERT(v == 0 || v == 1);
	*m |= (U32)v << MOVE_IS_PROMO_SHIFT;
}

static void set_move_promo_pt(Move* m, Piece_Type pt) {
	ASSERT(m);
	ASSERT(is_valid_pt(pt));
	*m = (*m & ~MOVE_PROMO_PT) | ((U32)pt << MOVE_PROMO_PT_SHIFT);
}

static void set_move_castle_type(Move* m, unsigned int castle_type) {
	ASSERT(m);
	ASSERT(is_valid_castle_type(castle_type));
	*m = (*m & ~MOVE_CASTLE_TYPE) | 
		((U32)castle_type << MOVE_CASTLE_TYPE_SHIFT);
}

static void set_move_need_safety_check(Move* m, int nsc) {
	ASSERT(m);
	ASSERT(nsc == 1 || nsc == 0);
	*m |= (U32)nsc << MOVE_NEED_SAFETY_CHECK_SHIFT;
}

// generate a packed Move bitfield from Unpacked_Move
NOINLINE static Move pack_move(const Unpacked_Move* m) {
	ASSERT(is_valid_square(m->src));
	ASSERT(is_valid_square(m->dest));
	ASSERT(is_valid_pt(m->src_pt));
	ASSERT(m->is_cap == 0 || m->is_cap == 1);
	ASSERT(is_valid_pt(m->cap_pt));
	ASSERT(m->cap_pt != WK || m->cap_pt != BK);
	ASSERT(m->is_promo == 0 || m->is_promo == 1);
	ASSERT(is_valid_pt(m->promo_pt));
	ASSERT(!m->is_promo || (m->promo_pt != WP &&
				            m->promo_pt != BP &&
				            m->promo_pt != WK &&
				            m->promo_pt != BK));
	ASSERT(is_valid_castle_type(m->castle_type));
	ASSERT(m->need_safety_check == 1 || m->need_safety_check == 0);

	Move move = (Move)0u;
	set_move_src(&move, m->src);
	set_move_dest(&move, m->dest);
	set_move_src_pt(&move, m->src_pt);
	set_move_is_capture_value(&move, m->is_cap);
	set_move_cap_pt(&move, m->cap_pt);
	set_move_is_promo_value(&move, m->is_promo);
	set_move_promo_pt(&move, m->promo_pt);
	set_move_castle_type(&move, m->castle_type);
	set_move_need_safety_check(&move, m->need_safety_check);
	return move;
}


/*======================================================================
 * Add Moves
 *
 * The following functions convert a bitboard of targets into moves,
 * and add those moves to a move list.
 *======================================================================*/

// add a move from a 'targets' bitboard to move list
// moves will be added to index 0 of move_list
// move is assumed to be a standard capture 
// 	(not promo, not en_passant, not castle)
//
// return number number of moves added
static int add_basic_capture(const Position* position,
		                     Move* move_list,
		                     Piece_Type pt,
		                     int src,
		                     Bitboard targets,
		                     int need_safety_check) {
	ASSERT(position);
	ASSERT(move_list);
	ASSERT(is_valid_pt(pt));
	ASSERT(is_valid_square(src));

	if (!targets) return 0;

	// serialiaze target bitboard into target array
	int moves_added = 0;
	unsigned int target_squares[NUM_SQUARES];
	int target_count = serialize(targets, target_squares);

	// add targets to move_list
	for (int j = 0; j < target_count; j++) {
		int dest = target_squares[j];
		Piece_Type cap_pt = get_piece_at_square(position, dest);
		ASSERT(is_valid_pt(cap_pt));
		ASSERT((pt < BP && cap_pt >= BP) || 
		       (pt >= BP && cap_pt < BP));

		Unpacked_Move unpacked_move = {
			src, dest, pt, 1, cap_pt,
			0, 0, 0u, need_safety_check
		};
		move_list[moves_added++] = pack_move(&unpacked_move);
	}
	return moves_added;
}

// add a move from a 'targets' bitboard to a move list
// moves will be added to index 0 of move_list
// move is assumed to be a quiet move 
// 	(not promo, not castle)
//
// return number of moves added
static int add_basic_quiet(Move* move_list,
		                   Piece_Type pt,
		                   int src,
		                   Bitboard targets,
		                   int need_safety_check) {
	ASSERT(move_list);
	ASSERT(is_valid_pt(pt));
	ASSERT(is_valid_square(src));
	ASSERT(!(pt == WP && sq_to_rank(src) == 6) && 
	       !(pt == BP && sq_to_rank(src) == 1));

	if (!targets) return 0;

	// serialiaze target bitboard into target array
	int moves_added = 0;
	unsigned int target_squares[NUM_SQUARES];
	int target_count = serialize(
			targets, 
			target_squares);

	// add targets to move_list
	for (int j = 0; j < target_count; j++) {
		int dest = target_squares[j];
		Unpacked_Move unpacked_move = {
			src, dest, pt, 0, 0, 
			0, 0, 0u, need_safety_check
		};
		move_list[moves_added++] = pack_move(&unpacked_move);
	}
	return moves_added;
}

// add castle moves if possible
// does not check for king moving through check (handled by make_move)
//
// return number of moves added
static int add_castle_moves(const Position* position, Move* move_list) {
	ASSERT(position);
	ASSERT(move_list);

	int moves_added   = 0;
	int side_to_move  = position->side_to_move;
	Bitboard occupied = position->occupied_board;
	Piece_Type pt     = WK + COLOR_OFFSET * side_to_move;

	Bitboard king_castle_mask  = (Bitboard)0b1100000 << 
                                 (7 * NUM_FILES * side_to_move);
	Bitboard queen_castle_mask = (Bitboard)0b1110 << 
                                 (7 * NUM_FILES * side_to_move);

	Bitboard king_castle  = get_kingside_castle(position);
	Bitboard queen_castle = get_queenside_castle(position);

	// add kingside castle if side has the right and intermediate squares
	// are empty
	if (king_castle && !(occupied & king_castle_mask)) {
		ASSERT((!side_to_move && get_piece_at_square(position, 4) == WK) || 
		       (side_to_move && get_piece_at_square(position, 60) == BK));
		ASSERT((!side_to_move && get_piece_at_square(position, 7) == WR) || 
		       (side_to_move && get_piece_at_square(position, 63) == BR));

		Unpacked_Move unpacked_move = {
			4 + NUM_FILES * (NUM_RANKS - 1) * side_to_move,
			6 + NUM_FILES * (NUM_RANKS - 1) * side_to_move,
			pt, 0, 0, 0, 0,
			WK_CASTLE_TYPE << (NUM_COLORS * side_to_move), 1
		};
		move_list[moves_added++] = pack_move(&unpacked_move);
	}

	// add queenside castle if side has the right and intermediate squares
	// are empty
	if (queen_castle && !(occupied & queen_castle_mask)) {
		ASSERT((!side_to_move && get_piece_at_square(position, 4) == WK) || 
		       (side_to_move && get_piece_at_square(position, 60) == BK));
		ASSERT((!side_to_move && get_piece_at_square(position, 0) == WR) || 
		       (side_to_move && get_piece_at_square(position, 56) == BR));

		Unpacked_Move unpacked_move = {
			4 + NUM_FILES * (NUM_RANKS - 1) * side_to_move,
			2 + NUM_FILES * (NUM_RANKS - 1) * side_to_move,
			pt, 0, 0, 0, 0,
			WQ_CASTLE_TYPE << (NUM_COLORS * side_to_move), 1
		};
		move_list[moves_added++] = pack_move(&unpacked_move);
	}
	return moves_added;
}

// add a move from a 'targets' bitboard to a move list
// moves will be added to index 0 of move_list
// move is assumed to be an en passant capture
//
// return number of moves added
static int add_ep_capture(const Position* position,
		                  Move* move_list,
        	              Piece_Type pt,
		                  int src,
		                  Bitboard targets,
		                  int need_safety_check) {
	ASSERT(position);
	ASSERT(move_list);
	ASSERT(pt == WP || pt == BP);
	ASSERT(is_valid_square(src));

	if (!targets) return 0;

	int side_to_move = position->side_to_move;
	int dest = get_ls1b(targets);
	Piece_Type cap_pt = get_piece_at_square(position, 
                                            dest - NUM_FILES + 
						                    (2 * NUM_FILES * side_to_move));

	ASSERT(dest == position->ep_sqr);
	ASSERT(cap_pt == WP || cap_pt == BP);

	Unpacked_Move unpacked_move = {
		src, dest, pt, 1, cap_pt,
		0, 0, 0u, need_safety_check
	};
	*move_list = pack_move(&unpacked_move);
	return 1;
}

// add a move from a 'targets' bitboard to a move list
// moves will be added to index 0 of move_list
// move is assumed to be a pawn promotion capture 
//
// return number of moves added
static int add_promo_capture(const Position* position,
		                     Move* move_list,
		                     Piece_Type pt,
		                     int src,
		                     Bitboard targets,
		                     int need_safety_check) {
	ASSERT(position);
	ASSERT(move_list);
	ASSERT(pt == WP || pt == BP);
	ASSERT(is_valid_square(src));
	ASSERT((pt == WP && sq_to_rank(src) == 6) || 
	       (pt == BP && sq_to_rank(src) == 1));

	if (!targets) return 0;

	// serialiaze target bitboard into target array
	int moves_added = 0;
	unsigned int target_squares[NUM_SQUARES];
	int target_count = serialize(targets, target_squares);

	// iterate through target squares, add move to move_list
	for (int j = 0; j < target_count; j++) {
		int dest = target_squares[j];
		Piece_Type cap_pt = get_piece_at_square(position, dest);
		ASSERT(is_valid_pt(cap_pt));

		// insert move for each promo type
		int color_offset = COLOR_OFFSET * position->side_to_move;
		Unpacked_Move unpacked_move = {
			src, dest, pt, 1, cap_pt,
			1, WQ + color_offset,
			0u, need_safety_check
		};
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WR + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WB + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WN + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);
	}
	return moves_added;
}

// add a move from a 'targets' bitboard to a move list
// moves will be added to index 0 of move_list
// move is assumed to be a pawn promotion quiet move (not a capture) 
//
// return number of moves added
static int add_promo_quiet(const Position* position,
		                   Move* move_list,
		                   Piece_Type pt,
		                   int src,
		                   Bitboard targets,
		                   int need_safety_check) {
	ASSERT(position);
	ASSERT(move_list);
	ASSERT(pt == WP || pt == BP);
	ASSERT(is_valid_square(src));
	ASSERT((pt == WP && sq_to_rank(src) == 6) || 
		   (pt == BP && sq_to_rank(src) == 1));

	if (!targets) return 0;

	// serialiaze target bitboard into target array
	int moves_added = 0;
	unsigned int target_squares[NUM_SQUARES];
	int target_count = serialize(targets, target_squares);

	// iterate through target squares, add move to move_list
	for (int j = 0; j < target_count; j++) {
		int dest = target_squares[j];

		// insert move for each promo type
		int color_offset = COLOR_OFFSET * position->side_to_move;
		Unpacked_Move unpacked_move = {
			src, dest, pt, 0, 0,
			1, WQ + color_offset,
			0u, need_safety_check
		};
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WR + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WB + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);

		unpacked_move.promo_pt   = WN + color_offset;
		move_list[moves_added++] = pack_move(&unpacked_move);
	}
	return moves_added;
}


/*======================================================================
 * Move Sorting
 *
 * Sort a set of moves according to the follow order of precedence:
 * - most valuable promotions
 * - most valuable captures
 * - least valuable source piece (if capturing)
 * - most valuable source piece (if not capturing)
 *
 * Sorting is used by the tactical move generator to examine moves
 * that are likely to be strong first which may reduce nodes searched.
 *======================================================================*/

// calculate move score according to precedence
// higher score = higher priority
static int move_score(Move m) {
	int score = 0;
	score += 100 * (int)get_move_is_promo(m) * (int)get_move_promo_pt(m);
	score += 10 * (int)get_move_is_capture(m) * (int)get_move_cap_pt(m);
	score += (int)get_move_is_capture(m) * (BK - (int)get_move_src_pt(m));
	score += (int)!(get_move_is_capture(m)) * (int)get_move_src_pt(m);
	return score;
}

// sort moves in descending order according to move score
// input start of move list and length
// uses quicksort algorithm
static void sort_moves(Move* ml, int len) {
	ASSERT(ml);
	if (len <= 1) return;

	int crossover = 0;
	int i         = 0;
	int j         = len - 1;
	int pivot_val = move_score(ml[0]);

	while (1) {
		while (move_score(ml[i]) > pivot_val) i++;
		while (move_score(ml[j]) < pivot_val) j--;
		if (i >= j) {
			crossover = j;
			break;
		}

		ASSERT(j >= 0);
		ASSERT(i < len);
		Move m  = ml[i];
		ml[i++] = ml[j];
		ml[j--] = m;
	}

	sort_moves(ml, crossover + 1);
	sort_moves(ml + crossover + 1, len - crossover - 1);
}


/*======================================================================
 * Move Generation
 *
 * The following functions are used to generate pseudo-legal moves. 
 * Pseudo-legal means some moves may leave the king in check and need to be 
 * tested after the move is made. The 'need safety check' bit in the Move 
 * bitfield will be high if a safety check is needed.
 *
 * Also included are special generators which only generate tactical
 * pseudo-legal moves. Tactical moves include captures, pawn promotions,
 * and king escape moves if the king is definitely in check.
 *======================================================================*/

// generate king moves and add to either tactical or quiet move list
// update num_ values
static void gen_king_moves(const Position* position, 
	                       Move* tact_moves, 
		                   Move* quiet_moves, 
		                   int* num_tact_moves, 
		                   int* num_quiet_moves,
		                   Bitboard opp_disjoint_targets) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);

	int side_to_move           = (int)position->side_to_move;
	Piece_Type pt              = WK + side_to_move * COLOR_OFFSET;
	Bitboard same_color_pieces = position->color_boards[side_to_move];
	Bitboard opp_color_pieces  = position->color_boards[side_to_move ^ 1u];

	ASSERT(position->piece_boards[pt]);
	int src = get_ls1b(position->piece_boards[pt]);

	// get legal targets
	Bitboard targets = get_king_targets(src);
	targets &= ~same_color_pieces;
	// remove squares where king is definitely in check
	targets &= ~opp_disjoint_targets;
	Bitboard capture_targets = targets & opp_color_pieces;
	Bitboard quiet_targets   = targets ^ capture_targets;

	*num_tact_moves += add_basic_capture(position, 
                                         tact_moves + *num_tact_moves,
			                             pt, src, capture_targets, 1);

	*num_quiet_moves += add_basic_quiet(quiet_moves + *num_quiet_moves, 
                                        pt, src, quiet_targets, 1);

	if (!get_bit(opp_disjoint_targets, src)) {
		*num_quiet_moves += add_castle_moves(position, 
                                             quiet_moves + *num_quiet_moves);
	}
}

// generate capture king moves
// generate escape moves if king is definitely in check
// update num_tact_moves
static void gen_tactical_king_moves(const Position* position, 
		                            Move* tact_moves, 
		                            int* num_tact_moves, 
		                            Bitboard opp_disjoint_targets) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);

	int side_to_move           = (int)position->side_to_move;
	Piece_Type pt              = WK + side_to_move * COLOR_OFFSET;
	Bitboard same_color_pieces = position->color_boards[side_to_move];
	Bitboard opp_color_pieces  = position->color_boards[side_to_move ^ 1u];

	ASSERT(position->piece_boards[pt]);
	int src = get_ls1b(position->piece_boards[pt]);

	// get legal targets
	Bitboard targets = get_king_targets(src);
	targets &= ~same_color_pieces;
	// remove squares where king is definitely in check
	targets &= ~opp_disjoint_targets;
	Bitboard capture_targets = targets & opp_color_pieces;
	Bitboard quiet_targets   = targets ^ capture_targets;

	*num_tact_moves += add_basic_capture(position, 
                                         tact_moves + *num_tact_moves,
			                             pt, src, capture_targets, 1);

    // if king is definitely in check, add potential quiet escape moves
	if (position->piece_boards[pt] & opp_disjoint_targets)
		*num_tact_moves += add_basic_quiet(tact_moves + *num_tact_moves,
				                           pt, src, quiet_targets, 1);
}

// generate knight moves and add to either tactical or quiet move list
// update num_ values
static void gen_knight_moves(const Position* position, 
		                     Move* tact_moves, 
		                     Move* quiet_moves, 
		                     int* num_tact_moves, 
		                     int* num_quiet_moves,
		                     int king_in_check,
		                     int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);

	int side_to_move      = (int)position->side_to_move;
	Piece_Type pt         = WN + side_to_move * COLOR_OFFSET;
	Bitboard knight_board = position->piece_boards[pt];

	if (!knight_board) return;

	int need_safety_check      = king_in_check || king_xrayed;
	Bitboard same_color_pieces = position->color_boards[side_to_move];
	Bitboard opp_color_pieces  = position->color_boards[side_to_move ^ 1u];

	// serialize knight squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(knight_board, piece_squares);

	// iterate through knights 
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];

		// get legal targets
		Bitboard targets = get_knight_targets(src);
		targets &= ~same_color_pieces;
		Bitboard capture_targets = targets & opp_color_pieces;

		*num_tact_moves += add_basic_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);
		if (!king_in_check) {
			Bitboard quiet_targets = targets ^ capture_targets;
			*num_quiet_moves += add_basic_quiet(quiet_moves + *num_quiet_moves,
					                            pt, src, quiet_targets,
			                                    need_safety_check);
		}
	}
}

// generate knight capture moves and add to tactical move list
// update num_tact_moves
static void gen_knight_captures(const Position* position, 
		                        Move* tact_moves, 
		                        int* num_tact_moves, 
		                        int king_in_check,
		                        int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);

	int side_to_move      = (int)position->side_to_move;
	Piece_Type pt         = WN + side_to_move * COLOR_OFFSET;
	Bitboard knight_board = position->piece_boards[pt];

	if (!knight_board) return;

	int need_safety_check      = king_in_check || king_xrayed;
	Bitboard same_color_pieces = position->color_boards[side_to_move];
	Bitboard opp_color_pieces  = position->color_boards[side_to_move ^ 1u];

	// serialize knight squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(knight_board, piece_squares);

	// iterate through knights
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];

		// get legal targets
		Bitboard targets = get_knight_targets(src);
		targets &= ~same_color_pieces;
		Bitboard capture_targets = targets & opp_color_pieces;

		*num_tact_moves += add_basic_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);
	}
}

// generate pawn promos and add to tactical move list
// promos may be captures or not
// update num_tact_moves
static void gen_pawn_promos(const Position* position, 
		                    Move* tact_moves, 
		                    int* num_tact_moves,
		                    int king_in_check,
		                    int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);

	// get pawn by color
	int side_to_move = (int)position->side_to_move;
	Piece_Type pt    = WP + side_to_move * COLOR_OFFSET;

	// get pawns on pre-promo rank (WHITE=6, BLACK=1)
	Bitboard pawn_board = position->piece_boards[pt];
	pawn_board          = get_rank(pawn_board, 6 - 5 * side_to_move);

	if (!pawn_board) return;

	int need_safety_check     = king_in_check || king_xrayed;
	Bitboard opp_color_pieces = position->color_boards[side_to_move ^ 1u];
	Bitboard occupied         = position->occupied_board;

	// serialize pawn squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side_to_move, src);
		capture_targets &= opp_color_pieces;

		*num_tact_moves += add_promo_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);
        // add quiet moves if king is not in check
		if (!king_in_check) {
			Bitboard quiet_targets = get_pawn_quiet_targets(side_to_move, src);
			quiet_targets &= ~occupied;

			*num_tact_moves += add_promo_quiet(position, 
					                           tact_moves + *num_tact_moves,
					                           pt, src, quiet_targets,
					                           need_safety_check);
		}
	}
}

// generate moves for pawns not promoting and not on starting squares
// add moves to tactical move list or quiet move list
// update num_ values
static void gen_pawn_standard_moves(const Position* position, 
		                            Move* tact_moves, 
		                            Move* quiet_moves, 
		                            int* num_tact_moves, 
		                            int* num_quiet_moves,
		                            int king_in_check,
		                            int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);


	// get pawn by color
	int side_to_move = (int)position->side_to_move;
	Piece_Type pt    = WP + side_to_move * COLOR_OFFSET;

	// extract ranks 3 through 6
	// ranks 2 and 7 are handled in special pawn generators
	// in a legal position pawns cannot be on 1 and 8
	const Bitboard STANDARD_PAWN_MOVE_MASK = (Bitboard)0xffffffff << 16;
	Bitboard pawn_board = position->piece_boards[pt] & STANDARD_PAWN_MOVE_MASK;

	if (!pawn_board) return;

	Bitboard occupied         = position->occupied_board;
	Bitboard opp_color_pieces = position->color_boards[side_to_move ^ 1u];
	int need_safety_check     = king_in_check || king_xrayed;

	// get en passant bit board
	ASSERT(position->ep_act == !!position->ep_act);
	Bitboard ep_board = (Bitboard)position->ep_act;
	ep_board = ep_board << position->ep_sqr;

	// serialize pawns squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];

		Bitboard capture_targets = get_pawn_capture_targets(side_to_move, src);
		Bitboard ep_capture_target = capture_targets & ep_board;
		capture_targets &= opp_color_pieces;

		*num_tact_moves += add_basic_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);
		*num_tact_moves += add_ep_capture(position, 
				                          tact_moves + *num_tact_moves,
				                          pt, src, ep_capture_target,
				                          need_safety_check);

        // add quiet moves if king is not in check
		if (!king_in_check) {
			Bitboard quiet_targets = get_pawn_quiet_targets(side_to_move, src);
			quiet_targets &= ~occupied;

			*num_quiet_moves += add_basic_quiet(quiet_moves + *num_quiet_moves,
					                            pt, src, quiet_targets,
					                            need_safety_check);
		}
	}
}

// generate capture moves for pawns not promoting 
// add moves to tactical move list 
// update num_tact_moves
static void gen_pawn_captures(const Position* position, 
		                      Move* tact_moves, 
		                      int* num_tact_moves, 
		                      int king_in_check,
		                      int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);

	// get pawn by color
	int side_to_move = (int)position->side_to_move;
	Piece_Type pt    = WP + side_to_move * COLOR_OFFSET;

	// extract ranks 3 through 6
	// ranks 2 and 7 are handled in special pawn generators
	// in a legal position pawns cannot be on 1 and 8
	const Bitboard STANDARD_PAWN_MOVE_MASK = (Bitboard)0xffffffffff << 
                                             (NUM_FILES + NUM_FILES * side_to_move);
	Bitboard pawn_board = position->piece_boards[pt] & STANDARD_PAWN_MOVE_MASK;

	if (!pawn_board) return;

	Bitboard opp_color_pieces = position->color_boards[side_to_move ^ 1u];
	int need_safety_check     = king_in_check || king_xrayed;

	// get en passant bit board
	ASSERT(position->ep_act == !!position->ep_act);
	Bitboard ep_board = (Bitboard)position->ep_act;
	ep_board = ep_board << position->ep_sqr;

	// serialize pawn squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side_to_move, src);
		Bitboard ep_capture_target = capture_targets & ep_board;
		capture_targets &= opp_color_pieces;

		*num_tact_moves += add_basic_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);

		*num_tact_moves += add_ep_capture(position, 
				                          tact_moves + *num_tact_moves,
				                          pt, src, ep_capture_target,
				                          need_safety_check);
	}
}

// generate moves for pawns on starting squares and add to either tactical or quiet move list
// update num_ values
static void gen_pawn_start_moves(const Position* position, 
		                         Move* tact_moves, 
		                         Move* quiet_moves, 
		                         int* num_tact_moves, 
		                         int* num_quiet_moves,
		                         int king_in_check,
		                         int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);

	// get pawn by color
	int side_to_move = (int)position->side_to_move;
	Piece_Type pt    = WP + side_to_move * COLOR_OFFSET;

	// pawns on start squars are isolated using start rank
	// pieces in front of starting pawns are copied to copy
	// 	rank in order to block double pawn move
	int start_rank    = 1 + 5 * side_to_move;
	int blocking_rank = 2 + 3 * side_to_move;
	int copy_rank     = 3 + 1 * side_to_move;

	// get pawns on start rank (WHITE=1, BLACK=6)
	Bitboard pawn_board = position->piece_boards[pt];
	pawn_board = get_rank(pawn_board, start_rank);

	if (!pawn_board) return;

	int need_safety_check     = king_in_check || king_xrayed;
	Bitboard opp_color_pieces = position->color_boards[side_to_move ^ 1u];
	Bitboard occupied         = position->occupied_board;

	Bitboard blocking_rank_board = get_rank(occupied, blocking_rank); 
	blocking_rank_board = blocking_rank_board >> (blocking_rank * NUM_FILES);
	blocking_rank_board = blocking_rank_board << (copy_rank * NUM_FILES);
	occupied |= blocking_rank_board;

	// serialize pawn squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side_to_move, src);
		capture_targets &= opp_color_pieces;

		*num_tact_moves += add_basic_capture(position, 
				                             tact_moves + *num_tact_moves,
				                             pt, src, capture_targets,
				                             need_safety_check);
        // add quiet moves if king is not in check
		if (!king_in_check) {
			// use modified bitboard to prevent double pawn push 
			// when first square is blocked
			Bitboard quiet_targets = get_pawn_quiet_targets(side_to_move, src);
			quiet_targets &= ~occupied;

			*num_quiet_moves += add_basic_quiet(quiet_moves + *num_quiet_moves,
					                            pt, src, quiet_targets,
					                            need_safety_check);
		}
	}
}

// generate pawn moves and add to either tactical or quiet move list
// update num_ values
static void gen_pawn_moves(const Position* position, 
		                   Move* tact_moves, 
		                   Move* quiet_moves, 
		                   int* num_tact_moves, 
		                   int* num_quiet_moves,
		                   int king_in_check,
		                   int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);

	gen_pawn_promos(
            position, 
            tact_moves, 
            num_tact_moves, 
            king_in_check, 
            king_xrayed);
	gen_pawn_start_moves(
            position, 
            tact_moves, 
            quiet_moves, 
			num_tact_moves, 
            num_quiet_moves,
			king_in_check, 
            king_xrayed);
	gen_pawn_standard_moves(
            position, 
            tact_moves, 
            quiet_moves, 
			num_tact_moves, 
            num_quiet_moves,
			king_in_check, 
            king_xrayed);
}

// generate TACTICAL pawn moves and add to tact_moves
// update num_ values
static void gen_tactical_pawn_moves(const Position* position, 
		                            Move* tact_moves, 
                                    int* num_tact_moves, 
		                            int king_in_check,
		                            int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);

	gen_pawn_promos(position, tact_moves, num_tact_moves, 
			        king_in_check, king_xrayed);

	gen_pawn_captures(position, tact_moves, num_tact_moves, 
			          king_in_check, king_xrayed);
}

// add by union to capture and quiet target bitboards from given Ray_Targets
// helper for sliding move generation
static void union_targets_from_ray(const Position* position, 
		                           const Ray_Targets* ray_targets, 
		                           Bitboard* capture_targets,
		                           Bitboard* quiet_targets) {
	ASSERT(position);
	ASSERT(ray_targets);
	ASSERT(capture_targets);
	ASSERT(quiet_targets);

	Bitboard opp_color_pieces = position->color_boards[position->side_to_move ^ 1u];
	Bitboard occupied = position->occupied_board;

	// retrieve ray mask, check if any squares in ray are occupied
	Bitboard ray_mask    = ray_targets->ray_mask;
	Bitboard ray_squares = ray_mask & occupied;

	// if any ray squares are occupied find blockers
	if (ray_squares) {
		// find first or last occupied square depending on ray direction
		int blocker_index;
		if (ray_targets->dir == POS_RAY) blocker_index = get_ls1b(ray_squares);
		else                             blocker_index = get_ms1b(ray_squares);

		// interesect potential captures with opposite colored pieces
		*capture_targets |= ray_targets->capture_target[blocker_index] & 
			                opp_color_pieces;
		*quiet_targets   |= ray_targets->quiet_targets[blocker_index];
	} else {
		// if no blocker, quiet targets are full ray
		*quiet_targets   |= ray_mask;
	}
}

// add by union to capture target bitboards from given Ray_Targets
// helper for sliding move generation
static void union_captures_from_ray(const Position* position, 
		                            const Ray_Targets* ray_targets, 
		                            Bitboard* capture_targets) {
	ASSERT(position);
	ASSERT(ray_targets);
	ASSERT(capture_targets);

	Bitboard opp_color_pieces = position->color_boards[position->side_to_move ^ 1u];
	Bitboard occupied = position->occupied_board;

	// retrieve ray mask, check if any squares in ray are occupied
	Bitboard ray_mask    = ray_targets->ray_mask;
	Bitboard ray_squares = ray_mask & occupied;

	// if any ray squares are occupied find blockers
	if (ray_squares) {
		// find first or last occupied square depending on ray direction
		int blocker_index;
		if (ray_targets->dir == POS_RAY) blocker_index = get_ls1b(ray_squares);
		else                             blocker_index = get_ms1b(ray_squares);

		// potential capture target 
		// interesect with opposite colored pieces
		*capture_targets |= ray_targets->capture_target[blocker_index] & 
			                opp_color_pieces;

	} 
}

// generate sliding piece moves and add to either tactical or quiet move list
// update num_ values
static void gen_sliding_moves(const Position* position, 
		                      Move* tact_moves, 
		                      Move* quiet_moves, 
		                      int* num_tact_moves, 
		                      int* num_quiet_moves,
		                      int king_in_check,
		                      int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(quiet_moves);
	ASSERT(num_tact_moves);
	ASSERT(num_quiet_moves);
	ASSERT(king_in_check == 0 || king_in_check == 1);
	ASSERT(king_xrayed   == 0 || king_xrayed   == 1);

	int side_to_move      = (int)position->side_to_move;
	int need_safety_check = king_in_check || king_xrayed;

	// iterate through sliding piece types
	Piece_Type sliders[NUM_SLIDING_TYPES_PER_SIDE] = {WB, WR, WQ};
	for (int sliders_i = 0; sliders_i < NUM_SLIDING_TYPES_PER_SIDE; sliders_i++) {

		Piece_Type pt = sliders[sliders_i] + side_to_move * COLOR_OFFSET;
		Bitboard piece_board = position->piece_boards[pt];

		if (!piece_board) continue;

		// serialize current sliding piece type into array
		unsigned int piece_squares[NUM_SQUARES];
		int piece_count = serialize(piece_board, piece_squares);

		// iterate through 'src' squares
		for (int i = 0; i < piece_count; i++) {
			int src                  = piece_squares[i];
			Bitboard capture_targets = 0u;
			Bitboard quiet_targets   = 0u;

			// generate diagonal slides for bishops and queens
			if (sliders_i == 0 || sliders_i == 2) {
				const Ray_Targets* up_right   = get_ray_up_right(src);
				const Ray_Targets* up_left    = get_ray_up_left(src);
				const Ray_Targets* down_right = get_ray_down_right(src);
				const Ray_Targets* down_left  = get_ray_down_left(src);

				union_targets_from_ray(position, up_right, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, up_left, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, down_right, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, down_left, &capture_targets, 
                                       &quiet_targets);
			}

			// generate straight line slides for rooks and queens
			if (sliders_i == 1 || sliders_i == 2) {
				const Ray_Targets* up    = get_ray_up(src);
				const Ray_Targets* down  = get_ray_down(src);
				const Ray_Targets* left  = get_ray_left(src);
				const Ray_Targets* right = get_ray_right(src);

				union_targets_from_ray(position, up, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, down, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, left, &capture_targets, 
                                       &quiet_targets);
				union_targets_from_ray(position, right, &capture_targets, 
                                       &quiet_targets);
			}

			if (capture_targets)
				*num_tact_moves += add_basic_capture(position, 
						                             tact_moves + *num_tact_moves,
						                             pt, src, capture_targets,
						                             need_safety_check);
			// king in check only counts for disjoint targets
			if (quiet_targets && !king_in_check)
				*num_quiet_moves += add_basic_quiet(quiet_moves + *num_quiet_moves, 
						                            pt, src, quiet_targets,
						                            need_safety_check);
		}
	}
}

// generate sliding piece captures and add to tactical move list
// update num_tact_moves
static void gen_sliding_captures(const Position* position, 
		                         Move* tact_moves, 
		                         int* num_tact_moves, 
		                         int king_in_check,
		                         int king_xrayed) {
	ASSERT(position);
	ASSERT(tact_moves);
	ASSERT(num_tact_moves);
	ASSERT(king_in_check == 0 || king_in_check == 1);
	ASSERT(king_xrayed   == 0 || king_xrayed   == 1);

	int side_to_move      = (int)position->side_to_move;
	int need_safety_check = king_in_check || king_xrayed;

	// iterate through sliding piece types
	Piece_Type sliders[NUM_SLIDING_TYPES_PER_SIDE] = {WB, WR, WQ};
	for (int sliders_i = 0; sliders_i < NUM_SLIDING_TYPES_PER_SIDE; sliders_i++) {

		Piece_Type pt        = sliders[sliders_i] + side_to_move * COLOR_OFFSET;
		Bitboard piece_board = position->piece_boards[pt];

		if (!piece_board) continue;

		// serialize current piece type squares into array
		unsigned int piece_squares[NUM_SQUARES];
		int piece_count = serialize(piece_board, piece_squares);

		// iterate through 'src' squares
		for (int i = 0; i < piece_count; i++) {
			int src                  = piece_squares[i];
			Bitboard capture_targets = 0u;

			// generate diagonal slides for bishops and queens
			if (sliders_i == 0 || sliders_i == 2) {
				const Ray_Targets* up_right   = get_ray_up_right(src);
				const Ray_Targets* up_left    = get_ray_up_left(src);
				const Ray_Targets* down_right = get_ray_down_right(src);
				const Ray_Targets* down_left  = get_ray_down_left(src);

				union_captures_from_ray(position, up_right, &capture_targets);
				union_captures_from_ray(position, up_left, &capture_targets);
				union_captures_from_ray(position, down_right, &capture_targets);
				union_captures_from_ray(position, down_left, &capture_targets);
			}

			// generate straight line slides for rooks and queens
			if (sliders_i == 1 || sliders_i == 2) {
				const Ray_Targets* up    = get_ray_up(src);
				const Ray_Targets* down  = get_ray_down(src);
				const Ray_Targets* left  = get_ray_left(src);
				const Ray_Targets* right = get_ray_right(src);

				union_captures_from_ray(position, up, &capture_targets);
				union_captures_from_ray(position, down, &capture_targets);
				union_captures_from_ray(position, left, &capture_targets);
				union_captures_from_ray(position, right, &capture_targets);
			}

			if (capture_targets)
				*num_tact_moves += add_basic_capture(position, 
						                             tact_moves + *num_tact_moves,
						                             pt, src, capture_targets,
						                             need_safety_check);
		}
	}
}

// get all disjoint capture targets from side (kings/knights/pawns)
static Bitboard get_disjoint_targets(const Position* position, int side) {
	Piece_Type                     pt;
	unsigned int                   target_squares[NUM_SQUARES];
	int                            target_count;
	Bitboard                       piece_board;
	Bitboard disjoint_targets    = 0u;
	const Bitboard* piece_boards = position->piece_boards;

	// pawns
	pt          = WP + COLOR_OFFSET * side;
	piece_board = piece_boards[pt];

	if (piece_board) {
		target_count = serialize(piece_board, target_squares);
		for (int i = 0; i < target_count; i++) {
			disjoint_targets |= get_pawn_capture_targets(side, target_squares[i]);
		}
	}

	// knights
	pt          = WN + COLOR_OFFSET * side;
	piece_board = piece_boards[pt];

	if (piece_board) {
		target_count = serialize(piece_board, target_squares);
		for (int i = 0; i < target_count; i++) {
			disjoint_targets |= get_knight_targets(target_squares[i]);
		}
	}

	// king
	pt                = WK + COLOR_OFFSET * side;
	int king_square   = get_ls1b(position->piece_boards[pt]);
	disjoint_targets |= get_king_targets(king_square);

	return disjoint_targets;
}

// return a bitboard of all sliding piece moves as if the board is empty
static Bitboard get_xray_targets(const Position* position, int side) {
	Piece_Type   pt0, pt1;
	Bitboard     combined_pieces;
	unsigned int target_squares[NUM_SQUARES];
	int          target_count;

	const Bitboard* piece_boards = position->piece_boards;
	Bitboard xrays               = 0u;

	// straight-line pieces
	pt0 = WR + COLOR_OFFSET * side;
	pt1 = WQ + COLOR_OFFSET * side;
	combined_pieces = piece_boards[pt0] | piece_boards[pt1];

	if (combined_pieces) {
		target_count = serialize(combined_pieces, target_squares);

		for (int i = 0; i < target_count; i++) {
			int sq = target_squares[i];
			xrays |= get_ray_up(sq)->ray_mask;
			xrays |= get_ray_down(sq)->ray_mask;
			xrays |= get_ray_left(sq)->ray_mask;
			xrays |= get_ray_right(sq)->ray_mask;
		}
	}

	// diagonal pieces
	pt0 = WB + COLOR_OFFSET * side;
	pt1 = WQ + COLOR_OFFSET * side;
	combined_pieces = piece_boards[pt0] | piece_boards[pt1];

	if (combined_pieces) {
		target_count = serialize(combined_pieces, target_squares);

		for (int i = 0; i < target_count; i++) {
			int sq = target_squares[i];
			xrays |= get_ray_up_left(sq)->ray_mask;
			xrays |= get_ray_up_right(sq)->ray_mask;
			xrays |= get_ray_down_left(sq)->ray_mask;
			xrays |= get_ray_down_right(sq)->ray_mask;
		}
	}
	return xrays;
}

// generate pseudo legal moves from position and store in move_list
// NO move ordering is applied beyond generation order
// move_list memory should be handled by calller and be adequately large
// return number of moves in list
static int gen_pseudo_moves(Move* move_list, const Position* position) {
	ASSERT(move_list);
	ASSERT(position);

	int side_to_move = (int)position->side_to_move;
	int opp_side     = side_to_move ^ 1u;

	// use to chunk moves into capture and quiet moves
	// tactical moves include promotion moves
	Move tact_moves[MOVE_LIST_SIZE];
	Move quiet_moves[MOVE_LIST_SIZE];
	int num_tact_moves  = 0;
	int num_quiet_moves = 0;

	Bitboard king_square = position->piece_boards[WK + COLOR_OFFSET * side_to_move];

	// find out if king is in check from disjoint targets
	// if so, only captures and king moves are allowed
	Bitboard opp_disjoint_targets = get_disjoint_targets(position, opp_side);
	int king_in_check             = !!(king_square & opp_disjoint_targets);

	// find out if king is x-rayed, if king is x-rayed or in check
	// a king safety check will need to be run on make move
	Bitboard opp_xrays = get_xray_targets(position, opp_side);
	int king_xrayed    = !!(opp_xrays & king_square);

	gen_pawn_moves(
			position, 
			tact_moves, 
			quiet_moves, 
			&num_tact_moves, 
			&num_quiet_moves,
			king_in_check,
			king_xrayed);
	gen_knight_moves(
			position, 
			tact_moves, 
			quiet_moves, 
			&num_tact_moves, 
			&num_quiet_moves,
			king_in_check,
			king_xrayed);
	gen_sliding_moves(
			position, 
			tact_moves, 
			quiet_moves, 
			&num_tact_moves, 
			&num_quiet_moves,
			king_in_check,
			king_xrayed);
	gen_king_moves(
			position, 
			tact_moves, 
			quiet_moves, 
			&num_tact_moves, 
			&num_quiet_moves,
			opp_disjoint_targets);

	// copy capture and quiet moves into move list
	int total_moves = num_tact_moves + num_quiet_moves;
	ASSERT(total_moves <= MOVE_LIST_SIZE);

	memcpy(move_list, 
           tact_moves, 
           num_tact_moves * sizeof(Move));
	memcpy(move_list + num_tact_moves, 
           quiet_moves, 
           num_quiet_moves * sizeof(Move));

	return total_moves;
}

// generate pseudo legal TACTICAL moves from position and store in move_list
// move ordering IS applied to these
// move_list memory should be handled by calller and be adequately large
// return number of moves in list
static int gen_pseudo_tactical_moves(Move* move_list, const Position* position) {
	ASSERT(move_list);
	ASSERT(position);

	int side_to_move   = (int)position->side_to_move;
	int opp_side       = side_to_move ^ 1u;
	int num_tact_moves = 0;

	Bitboard king_square = position->piece_boards[WK + COLOR_OFFSET * side_to_move];

	// find out if king is in check from disjoint targets
	// if so, only captures and king moves are allowed
	Bitboard opp_disjoint_targets = get_disjoint_targets(position, opp_side);
	int king_in_check             = !!(king_square & opp_disjoint_targets);

	// find out if king is x-rayed, if king is x-rayed or in check
	// a king safety check will need to be run on make move
	Bitboard opp_xrays = get_xray_targets(position, opp_side);
	int king_xrayed    = !!(opp_xrays & king_square);

	gen_tactical_pawn_moves(
			position, 
			move_list, 
			&num_tact_moves, 
			king_in_check,
			king_xrayed);
	gen_knight_captures(
			position, 
			move_list, 
			&num_tact_moves, 
			king_in_check,
			king_xrayed);
	gen_sliding_captures(
			position, 
			move_list, 
			&num_tact_moves, 
			king_in_check,
			king_xrayed);
	gen_tactical_king_moves(
			position, 
			move_list, 
			&num_tact_moves, 
			opp_disjoint_targets);

	// apply move ordering
	sort_moves(move_list, num_tact_moves);
	return num_tact_moves;
}


/*======================================================================
 * Move Counting
 *
 * The following functions are used to approximate the number of legal
 * moves in a position. Some moves that are counted are moves that would
 * leave the king in check. Castling options and en passant captures are 
 * not counted.
 *
 * Counting functions are stripped down vesions of the move generation
 * functions.
 *======================================================================*/

// count the number of king moves
static int count_king_moves(const Position* position, 
		                    int side,
		                    Bitboard opp_disjoint_targets) {
	ASSERT(position);

	int mc                     = 0;
	Piece_Type pt              = WK + side * COLOR_OFFSET;
	Bitboard same_color_pieces = position->color_boards[side];
	Bitboard opp_color_pieces  = position->color_boards[side ^ 1u];

	ASSERT(position->piece_boards[pt]);
	int src = get_ls1b(position->piece_boards[pt]);

	// get legal targets
	Bitboard targets = get_king_targets(src);
	targets &= ~same_color_pieces;
	// remove squares where king is definitely in check
	targets &= ~opp_disjoint_targets;
	Bitboard capture_targets = targets & opp_color_pieces;
	Bitboard quiet_targets = targets ^ capture_targets;

	mc += get_pop_count(capture_targets);
	mc += get_pop_count(quiet_targets);
	// castling not counted
	return mc;
}

// count the number of knight moves
static int count_knight_moves(const Position* position, 
		                      int side,
		                      int king_in_check) {
	ASSERT(position);

	int mc                = 0;
	Piece_Type pt         = WN + side * COLOR_OFFSET;
	Bitboard knight_board = position->piece_boards[pt];

	if (!knight_board) return 0;

	Bitboard same_color_pieces = position->color_boards[side];
	Bitboard opp_color_pieces  = position->color_boards[side ^ 1u];

	// serialize knight squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(knight_board, piece_squares);

	// iterate through knights 
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard targets = get_knight_targets(src);
		targets &= ~same_color_pieces;
		Bitboard capture_targets = targets & opp_color_pieces;
		mc += get_pop_count(capture_targets);

        // count quiet moves if king is not in check
		if (!king_in_check) {
			Bitboard quiet_targets = targets ^ capture_targets;
			mc += get_pop_count(quiet_targets);
		}
	}
	return mc;
}

// count the number of pawn promos
static int count_pawn_promos(const Position* position, 
		                     int side,
		                     int king_in_check) {
	ASSERT(position);

	int mc        = 0;
	Piece_Type pt = WP + side * COLOR_OFFSET;

	// get pawns on pre-promo rank (WHITE=6, BLACK=1)
	Bitboard pawn_board = position->piece_boards[pt];
	pawn_board          = get_rank(pawn_board, 6 - 5 * side);
	if (!pawn_board) return 0;

	Bitboard opp_color_pieces = position->color_boards[side ^ 1u];
	Bitboard occupied         = position->occupied_board;

	// serialize pawns into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side, src);
		capture_targets &= opp_color_pieces;
		mc += get_pop_count(capture_targets);

        // count quiet moves if king is not in check
		if (!king_in_check) {
			Bitboard quiet_targets = get_pawn_quiet_targets(side, src);
			quiet_targets &= ~occupied;
			mc += get_pop_count(quiet_targets);
		}
	}
	return mc;
}

// count the number of standard pawn moves (not promotions or start moves)
static int count_pawn_standard_moves(const Position* position, 
		                             int side,
		                             int king_in_check) {
	ASSERT(position);

	int mc        = 0;
	Piece_Type pt = WP + side * COLOR_OFFSET;

	// extract ranks 3 through 6
	// ranks 2 and 7 are handled in special pawn generators
	// in a legal position pawns cannot be on 1 and 8
	const Bitboard STANDARD_PAWN_MOVE_MASK = (Bitboard)0xffffffff << 16;
	Bitboard pawn_board = position->piece_boards[pt] & STANDARD_PAWN_MOVE_MASK;

	if (!pawn_board) return 0;

	Bitboard occupied         = position->occupied_board;
	Bitboard opp_color_pieces = position->color_boards[side ^ 1u];

	// serialize pawn squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side, src);
		capture_targets &= opp_color_pieces;
		mc += get_pop_count(capture_targets);

        // count quiet moves if king is not in check
		if (!king_in_check) {
			Bitboard quiet_targets = get_pawn_quiet_targets(side, src);
			quiet_targets &= ~occupied;
			mc += get_pop_count(quiet_targets);
		}
	}
	return mc;
}

// count the number of pawn start moves
static int count_pawn_start_moves(const Position* position, 
		                          int side,
		                          int king_in_check) {
	ASSERT(position);

	int mc        = 0;
	Piece_Type pt = WP + side * COLOR_OFFSET;

	// pawns on start squars are isolated using start rank
	// pieces in front of starting pawns are copied to copy
	// 	rank in order to block double pawn move
	int start_rank    = 1 + 5 * side;
	int blocking_rank = 2 + 3 * side;
	int copy_rank     = 3 + 1 * side;

	// get pawns on start rank (WHITE=1, BLACK=6)
	Bitboard pawn_board = position->piece_boards[pt];
	pawn_board = get_rank(pawn_board, start_rank);

	if (!pawn_board) return 0;

	Bitboard opp_color_pieces = position->color_boards[side ^ 1u];
	Bitboard occupied         = position->occupied_board;

	Bitboard blocking_rank_board = get_rank(occupied, blocking_rank); 
	blocking_rank_board = blocking_rank_board >> (blocking_rank * NUM_FILES);
	blocking_rank_board = blocking_rank_board << (copy_rank * NUM_FILES);
	occupied |= blocking_rank_board;

	// serialize pawn squares into array
	unsigned int piece_squares[NUM_SQUARES];
	int piece_count = serialize(pawn_board, piece_squares);

	// iterate through pawn squares
	for (int i = 0; i < piece_count; i++) {
		int src = piece_squares[i];
		Bitboard capture_targets = get_pawn_capture_targets(side, src);
		capture_targets &= opp_color_pieces;
		mc += get_pop_count(capture_targets);
        
        // count quiet moves if king is not in check
		if (!king_in_check) {
			// use modified bitboard to prevent double pawn push 
			// when first square is blocked
			Bitboard quiet_targets = get_pawn_quiet_targets(side, src);
			quiet_targets &= ~occupied;
			mc += get_pop_count(quiet_targets);
		}
	}
	return mc;
}

// count the number of pawn moves
static int count_pawn_moves(const Position* position, 
		                    int side,
		                    int king_in_check) {
	ASSERT(position);
	int c = count_pawn_promos(position, side, king_in_check);
	c += count_pawn_start_moves(position, side, king_in_check);
	c += count_pawn_standard_moves(position, side, king_in_check);
	return c;
}


// count the number of sliding moves
static int count_sliding_moves(const Position* position, 
		                       int side,
		                       int king_in_check) {
	ASSERT(position);
	ASSERT(!!king_in_check == king_in_check);

	int mc = 0;

	// iterate through sliding piece types
	Piece_Type sliders[NUM_SLIDING_TYPES_PER_SIDE] = {WB, WR, WQ};
	for (int sliders_i = 0; sliders_i < NUM_SLIDING_TYPES_PER_SIDE; sliders_i++) {

		Piece_Type pt        = sliders[sliders_i] + side * COLOR_OFFSET;
		Bitboard piece_board = position->piece_boards[pt];
		if (!piece_board) continue;

		// serialize current piece type squares into array
		unsigned int piece_squares[NUM_SQUARES];
		int piece_count = serialize(piece_board, piece_squares);

		// iterate through 'src' squares
		for (int i = 0; i < piece_count; i++) {
			int src                  = piece_squares[i];
			Bitboard capture_targets = 0u;
			Bitboard quiet_targets   = 0u;

			// generate diagonal slides for bishops and queens
			if (sliders_i == 0 || sliders_i == 2) {
				const Ray_Targets* up_right   = get_ray_up_right(src);
				const Ray_Targets* up_left    = get_ray_up_left(src);
				const Ray_Targets* down_right = get_ray_down_right(src);
				const Ray_Targets* down_left  = get_ray_down_left(src);

				union_targets_from_ray(position, up_right, 
						               &capture_targets, 
						               &quiet_targets);
				union_targets_from_ray(position, up_left, 
						               &capture_targets, 
						               &quiet_targets);
				union_targets_from_ray(position, down_right, 
						               &capture_targets, 
						               &quiet_targets);
				union_targets_from_ray(position, down_left, 
						               &capture_targets, 
						               &quiet_targets);
			}

			// generate straight line slides for rooks and queens
			if (sliders_i == 1 || sliders_i == 2) {
				const Ray_Targets* up    = get_ray_up(src);
				const Ray_Targets* down  = get_ray_down(src);
				const Ray_Targets* left  = get_ray_left(src);
				const Ray_Targets* right = get_ray_right(src);

				union_targets_from_ray(
						position, up, 
						&capture_targets, 
						&quiet_targets);
				union_targets_from_ray(
						position, down, 
						&capture_targets, 
						&quiet_targets);
				union_targets_from_ray(
						position, left, 
						&capture_targets, 
						&quiet_targets);
				union_targets_from_ray(
						position, right, 
						&capture_targets, 
						&quiet_targets);
			}
			mc += get_pop_count(capture_targets);
			// king in check only counts for disjoint attacks
			if (!king_in_check) mc += get_pop_count(quiet_targets);
		}
	}
	return mc;
}

// count the approximate number of pseudo-legal moves for side (white/black)
static int count_pseudo_moves(const Position* p, int side) {
	ASSERT(p);
	int mc               = 0;
	Bitboard king_square = p->piece_boards[WK + COLOR_OFFSET * side];

	// find out if king is in check from disjoint targets
	// if so, only captures and king moves are allowed
	Bitboard opp_disjoint_targets = get_disjoint_targets(p, side ^ 1u);
	int king_in_check             = !!(king_square & opp_disjoint_targets);

	mc += count_pawn_moves(p, side, king_in_check);
	mc += count_knight_moves(p, side, king_in_check);
	mc += count_sliding_moves(p, side, king_in_check);
	mc += count_king_moves(p, side, opp_disjoint_targets);
	return mc;
}


/*======================================================================
 * Move Making
 *
 * Apply a Move bitfield to a position. The engine currently operates
 * on a copy-make scheme so there is no need for unmaking functions
 *======================================================================*/

// swap source piece from src to dest, handle castling as well
// could be used to make or unmake move
// update piece-square eval values 
NOINLINE static void make_move_update_bitboards(Position* position, Move move) {
	const int side_to_move         = (int)position->side_to_move;
	const int src                  = (int)get_move_src(move);
	const int dest                 = (int)get_move_dest(move);
	const Piece_Type src_pt        = get_move_src_pt(move);
	const unsigned int castle_type = (unsigned int)get_move_castle_type(move);
	Bitboard* const piece_boards   = position->piece_boards;

	// dest piece is the same as source piece unless move is a promo
	Piece_Type dest_pt = src_pt; 
	if (get_move_is_promo(move)) {
		dest_pt = get_move_promo_pt(move);
		ASSERT(is_valid_pt(dest_pt));
		ASSERT(dest_pt != WK || dest_pt != BK || dest_pt != WP || dest_pt != BP);

	}

	ASSERT(is_valid_square(src));
	ASSERT(is_valid_square(dest));
	ASSERT(is_valid_pt(src_pt));
	ASSERT(is_valid_pt(dest_pt));
	ASSERT(is_valid_castle_type(castle_type));

	// flip source piece
	Bitboard src_swapper = (Bitboard)1u << src;
	piece_boards[src_pt]                 ^= src_swapper;
	position->color_boards[side_to_move] ^= src_swapper;

	// flip dest piece 
	Bitboard dest_swapper = (Bitboard)1u << dest;
	piece_boards[dest_pt]                ^= dest_swapper;
	position->color_boards[side_to_move] ^= dest_swapper;

	// eval updates
	update_psq_remove(position, src_pt, src);
	update_psq_add(position, dest_pt, dest);

	// hash updates
	hash_piece(position, src_pt, src);
	hash_piece(position, dest_pt, dest);

	// update rook bitboards for a castle move
	// king is handled through src and dest fields
	const Bitboard krook_swap    = (Bitboard)0b10100000u;
	const Bitboard qrook_swap    = (Bitboard)0b1001;
	const int black_castle_shift = NUM_FILES * (NUM_RANKS - 1);
	const int WKR                = 7;
	const int WQR                = 0;
	const int BKR                = 63;
	const int BQR                = 56;

	if (castle_type) {
		ASSERT(src_pt == WK + COLOR_OFFSET * side_to_move);

		int rook_src          = 0;
		int rook_dest         = 0;
		Bitboard rook_swapper = 0u;

		switch (castle_type) {
			case WK_CASTLE_TYPE:
				ASSERT(!side_to_move);
				rook_swapper = krook_swap;
				rook_src     = WKR;
				rook_dest    = WKR - 2;
				break;

			case WQ_CASTLE_TYPE:
				ASSERT(!side_to_move);
				rook_swapper = qrook_swap;
				rook_src     = WQR;
				rook_dest    = WQR + 3;
				break;

			case BK_CASTLE_TYPE:
				ASSERT(side_to_move);
				rook_swapper = krook_swap << black_castle_shift;
				rook_src     = BKR;
				rook_dest    = BKR - 2;
				break;

			case BQ_CASTLE_TYPE:
				ASSERT(side_to_move);
				rook_swapper = qrook_swap << black_castle_shift;
				rook_src     = BQR;
				rook_dest    = BQR + 3;
				break;
			default:
				ASSERT(0);
		}
		// flip rooks
		Piece_Type rook_pt = WR + COLOR_OFFSET * side_to_move;
		piece_boards[rook_pt]                ^= rook_swapper;
		position->color_boards[side_to_move] ^= rook_swapper;

		// update eval
		update_psq_remove(position, rook_pt, rook_src);
		update_psq_add(position, rook_pt, rook_dest);

		// update hash
		hash_piece(position, rook_pt, rook_src);
		hash_piece(position, rook_pt, rook_dest);

	} else if (get_move_is_capture(move)) {
		int cap_square    = dest;
		Piece_Type cap_pt = get_move_cap_pt(move);
		ASSERT(is_valid_pt(cap_pt));

		// update capture piece if move is an ep capture
		if (position->ep_act) {
			int ep_square = position->ep_sqr;
			if (dest == ep_square) {
				ASSERT(src_pt == (int)(WP + COLOR_OFFSET * side_to_move));
				ASSERT(cap_pt == (int)(WP + COLOR_OFFSET * (side_to_move ^ 1u)));
				cap_square += -NUM_FILES + (2 * NUM_FILES * side_to_move);
			}
		}
		// flip capture piece
		Bitboard cap_swapper = (Bitboard)1u << cap_square;
		piece_boards[cap_pt]                      ^= cap_swapper;
		position->color_boards[side_to_move ^ 1u] ^= cap_swapper;

		// eval update
		update_psq_remove(position, cap_pt, cap_square);

		// hash update
		hash_piece(position, cap_pt, cap_square);
	}
	position->occupied_board = position->color_boards[WHITE] | 
		                       position->color_boards[BLACK];

    VALIDATE(position);
}

// return 1 if square is attacked by side, 0 if not
static int is_square_attacked(const Position* position, int square, int side) {
	ASSERT(position);
	ASSERT(is_valid_square(square));
	ASSERT(side == WHITE || side == BLACK);

	Bitboard occupied            = position->occupied_board;
	const Bitboard* piece_boards = position->piece_boards;
	Bitboard targets;
	Piece_Type pt0, pt1;

	// Pretend each piece type is at the square to test.
	// If the fake piece could capture a piece of the
	// same type, then the square is attacked because that
	// piece could attack the square to test as well.

	// knights
	pt0     = WN + COLOR_OFFSET * side;
	targets = get_knight_targets(square);
	if (piece_boards[pt0] & targets) return 1;

	// king
	pt0     = WK + COLOR_OFFSET * side;
	targets = get_king_targets(square);
	if (piece_boards[pt0] & targets) return 1;

	// pawns
	pt0     = WP + COLOR_OFFSET * side;
	targets = get_pawn_capture_targets(side ^ 1u, square);
	if (piece_boards[pt0] & targets) return 1;

	// straight line sliders
	// only check if rooks or queens are on the board
	pt0                          = WR + COLOR_OFFSET * side;
	pt1                          = WQ + COLOR_OFFSET * side;
	Bitboard straight_line_board = piece_boards[pt0] | piece_boards[pt1];

	const Ray_Targets* ray_up    = get_ray_up(square);
	const Ray_Targets* ray_down  = get_ray_down(square);
	const Ray_Targets* ray_left  = get_ray_left(square);
	const Ray_Targets* ray_right = get_ray_right(square);
	Bitboard straight_rays       = ray_up->ray_mask   | 
                                   ray_down->ray_mask | 
		                           ray_left->ray_mask | 
                                   ray_right->ray_mask;

	// continue test if straight rays intersect with a rook or queen
	if (straight_rays & straight_line_board) {
		targets = ray_up->ray_mask & occupied;
		if (targets) {
			int blocker = get_ls1b(targets);
			if (get_bit(straight_line_board, blocker)){
				return 1;
			}
		}

		targets = ray_right->ray_mask & occupied;
		if (targets) {
			int blocker = get_ls1b(targets);
			if (get_bit(straight_line_board, blocker)) {
				return 1;
			}
		}

		targets = ray_left->ray_mask & occupied;
		if (targets) {
			int blocker = get_ms1b(targets);
			if (get_bit(straight_line_board, blocker)) {
				return 1;
			}
		}

		targets = ray_down->ray_mask & occupied;
		if (targets) {
			int blocker = get_ms1b(targets);
			if (get_bit(straight_line_board, blocker)) {
				return 1;
			}
		}
	}

	// diagonal sliders
	// only check if bishops or queens are on the board
	pt0                     = WB + COLOR_OFFSET * side;
	pt1                     = WQ + COLOR_OFFSET * side;
	Bitboard diagonal_board = piece_boards[pt0] | piece_boards[pt1];

	const Ray_Targets* ray_up_right   = get_ray_up_right(square);
	const Ray_Targets* ray_up_left    = get_ray_up_left(square);
	const Ray_Targets* ray_down_right = get_ray_down_right(square);
	const Ray_Targets* ray_down_left  = get_ray_down_left(square);
	Bitboard diag_rays                = ray_up_right->ray_mask   | 
                                        ray_up_left->ray_mask    | 
		                                ray_down_right->ray_mask | 
                                        ray_down_left->ray_mask;

	// continue test if diagonal rays intersect with a bishop or queen
	if (diag_rays & diagonal_board) {
		targets = ray_up_right->ray_mask & occupied;
		if (targets) {
			int blocker = get_ls1b(targets);
			if (get_bit(diagonal_board, blocker)) {
				return 1;
			}
		}

		targets = ray_up_left->ray_mask & occupied;
		if (targets) {
			int blocker = get_ls1b(targets);
			if (get_bit(diagonal_board, blocker)) {
				return 1;
			}
		}

		targets = ray_down_right->ray_mask & occupied;
		if (targets) {
			int blocker = get_ms1b(targets);
			if (get_bit(diagonal_board, blocker)) {
				return 1;
			}
		}

		targets = ray_down_left->ray_mask & occupied;
		if (targets) {
			int blocker = get_ms1b(targets);
			if (get_bit(diagonal_board, blocker)) {
				return 1;
			}
		}
	}
	return 0;
}

// Apply move to position
// Position may be corrupted if move is not legal, make a copy first
// Return 0 on move applied, 1 on move is not legal (king in check)
NOINLINE static int make_move(Position* position, Move move) {
	ASSERT(position);

	Piece_Type src_pt = get_move_src_pt(move);
	int side_to_move  = position->side_to_move;
	int src           = (int)get_move_src(move);
	int dest          = (int)get_move_dest(move);

	// swap src and dest on bitboards
	make_move_update_bitboards(position, move);

	// safety check if needed
	if (get_move_need_safety_check(move)) {
        Piece_Type kpt  = WK + COLOR_OFFSET * side_to_move;
		int king_square = get_ls1b(position->piece_boards[kpt]);
		if (is_square_attacked(position, king_square, side_to_move ^ 1u))
			return 1;
	}

	// test castle move is fully legal
	const int WK_SQUARE = 4;
	const int BK_SQUARE = 60;
	U64 castle_type     = get_move_castle_type(move);
	if (castle_type) {
		// can't castle out of check
		if (is_square_attacked(position, src, !side_to_move))
			return 1;

		switch (castle_type) {
			case WK_CASTLE_TYPE:
				ASSERT(!side_to_move);
				if (is_square_attacked(position, WK_SQUARE + 1, BLACK)) {
					return 1;
				}
				break;

			case WQ_CASTLE_TYPE:
				ASSERT(!side_to_move);
				if (is_square_attacked(position, WK_SQUARE - 1, BLACK)) {
					return 1;
				}
				break;

			case BK_CASTLE_TYPE:
				ASSERT(side_to_move);
				if (is_square_attacked(position, BK_SQUARE + 1, WHITE)) {
					return 1;
				}
				break;

			case BQ_CASTLE_TYPE:
				ASSERT(side_to_move);
				if (is_square_attacked(position, BK_SQUARE - 1, WHITE)) {
					return 1;
				}
				break;
			default:
				ASSERT(0);
		}
	}

	// remove current state from hash
	hash_state(position);

	// incremental updates
	ASSERT(side_to_move == 1 || side_to_move == 0);
	position->fullmoves    += side_to_move;
	position->side_to_move ^= 1u;

	// update ep square
	if (src_pt == WP + COLOR_OFFSET * side_to_move &&
		dest - (src - 4 * NUM_FILES * side_to_move) == 2 * NUM_FILES) {

		position->ep_act = 1u;
		position->ep_sqr = (unsigned char)(dest - NUM_FILES + (2 * NUM_FILES * side_to_move));
	} else {
		position->ep_act = 0u;
	}

	// update castle rights
	position->castle_rights &= castle_rights_updater[src] & castle_rights_updater[dest];

	// update halfmoves
	if (get_move_is_capture(move) || src_pt == WP + COLOR_OFFSET * side_to_move)
		position->halfmoves = 0;
	else
		position->halfmoves++;

	// add updated state to hash
	hash_state(position);

	VALIDATE(position);
	return 0;
}

/*
   void unmake_move(Position* position, Move move) {
// copy state
position->state_field = move >> MOVE_STATE_COPY_SHIFT;
// undo incremental update
position->side_to_move ^= 1u;
ASSERT(position->side_to_move == 0 || position->side_to_move == 1);
position->fullmoves -= position->side_to_move;
// undo bitboard
make_move_update_bitboards(position, move);
}
*/

// convert Move to AMove (defined in "engine.h" for external use)
static void move_to_amove(AMove am, Move m) {
	int src = (int)get_move_src(m);
	int dest = (int)get_move_dest(m);
	ASSERT(is_valid_square(src));
	ASSERT(is_valid_square(dest));

	am[0] = (char)sq_to_file(src) + 'a';
	am[1] = (char)sq_to_rank(src) + '1';
	am[2] = (char)sq_to_file(dest) + 'a';
	am[3] = (char)sq_to_rank(dest) + '1';

	if (get_move_is_promo(m)) {
		char c;
		switch(get_move_promo_pt(m)) {
			case WQ: case BQ:   c = 'q'; break;
			case WR: case BR:   c = 'r'; break;
			case WB: case BB:   c = 'b'; break;
			case WN: case BN:   c = 'n'; break;
			default: ASSERT(0); c = ' ';
		}
		am[4] = c;
		am[5] = '\0';
	} else {
		am[4] = '\0';
	}
}

// make a move on demand to Position p
// input a null-terminated AMove
// position may be corrupted if move is not legal, make a copy first
// 
// return 0 if the move is succesfully applied
// return 1 if the move failed for any reason
static int manual_make_move(Position* p, AMove move) {
    ASSERT(p);
    ASSERT(move);

    // find possible moves
    Move ml[MOVE_LIST_SIZE];
    int mc = gen_pseudo_moves(ml, p);

    for (int i = 0; i < mc; i++) {
        // convert move list move to an AMove
        AMove curr_mv;
        move_to_amove(curr_mv, ml[i]);
        // if moves are the same, try to make move
        if (!strcmp(curr_mv, move)) 
            return make_move(p, ml[i]);
    }
    return 1;
}
