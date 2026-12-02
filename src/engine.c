#include "engine.h"

#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <threads.h>

/*======================================================================
 * Internal Types and Constants
 *======================================================================*/
#define ASSERT(x) assert((x))

typedef uint64_t U64, Bitboard, Bitfield, Hash;

#ifdef WINDOWS
#define NOINLINE __declspec(noinline)
#endif

#define NUM_SQUARES 64
#define NUM_FILES 8
#define NUM_RANKS 8
#define NUM_COLORS 2
#define WHITE 0u
#define BLACK 1u
#define COLOR_OFFSET 6	// BP-WP=6,...,BK-WK=6
#define NUM_PIECE_TYPES 12
#define NUM_PIECE_TYPES_PER_SIDE 6
typedef enum {WP = 0, WN, WB, WR, WQ, WK, BP, BN, BB, BR, BQ, BK} Piece_Type;

// position info
// TODO decide on encoding or raw variables
typedef struct {
	// piece bitboards
	// square mapping reference is provided in square_mapping.xlsx
	Bitboard piece_boards[NUM_PIECE_TYPES];	

	/* Incrementally Updated on Make/Unmake Move */
	unsigned int side_to_move;
	int fullmoves;
	Bitboard color_boards[NUM_COLORS];
	Bitboard occupied_board;       // all occupied squares (white | black)
	
	/* Set and Copied on Make/Unmake Move */
	Bitfield state_field;
	// bitfield of auxilary position information
	//
	// bits		| data
	// ---------------------------------------------
	// 0		= is en passant inactive
	// 1-6		= en passant square
	// 7		= White kingside castle
	// 8		= White queenside castle
	// 9		= Black kingside castle
	// 10		= Black queenside castle
	// 11-18	= halfmove clock

	// piece square values, updated incrementally during make_move()
	int psq_mg;
	int psq_eg;
	int gamephase;

	Hash hash;                     // hash of position
} Position;

typedef U64 Move;                      // internal move encoding
// bitfield of move information
//
// bits		| data
// ---------------------------------------------
// 0-5		= source square
// 6-11		= destination square
// 12-15	= source piece type
// 16		= is a capture
// 17-20	= captured piece type
// 21		= is a promotion
// 22-25	= promotion piece type
// 26-29 	= castle type
// 30		= need safety check
// 31-49	= position state field

// transposition table entry node type
typedef enum {
	EMPTY_ENTRY = 0,               // TT_Entry is not set
	PV_NODE,
	ALL_NODE, 
	CUT_NODE
} TTNode_Type;

// transposition table entry
typedef struct {
	Hash hash;		       // position hash
	unsigned char node_type;       // see defines
	unsigned char depth;           // depth to search of position
	int score;                     // position eval
	Move best_move;                // best move in position, 0 if none
} TT_Entry;

// principle variation
#define MAX_PV_LINE 50
typedef struct {
	int num_moves;
	Move moves[MAX_PV_LINE];
} PV_Line;

/*======================================================================
 * Global Engine State
 *======================================================================*/
typedef struct {
	atomic_int score;              // search score in centipawns
	atomic_ullong nodes;           // nodes searched
	atomic_int depth;              // current search depth
	PV_Line pv;                    // principle variation
	mtx_t pv_mut;                  // pv mutex
} Search_Stats;

struct FSquid {
	Position pos;                  // current position
	TT_Entry* tt;                  // transposition table
	int tt_size;                   // transposition table size
	Hash tt_key;                   // usage: hash & key = table index
	atomic_char HALT;              // flag to halt search
	atomic_char SEARCHING;         // flag indicating search is running
	Search_Stats STATS;            // stats from current or last search
} GLOBAL;

/*======================================================================
 * Direct Includes
 *
 * These source files are include directly without headers due to
 * their tight integration with other areas of the code. They are
 * seperated only for clarity.
 *======================================================================*/
#include "bit.c"                       // bitwise operations on U64s
#include "zobrist.c"                   // zobrist keys for hashing
#include "eval.c"                      // piece square tables
#include "position.c"                  // position helpers
#include "target.c"                    // precomputed target tables
#include "tt.c"                        // transposition table helpers
#include "move.c"                      // move generation and move making
#include "search.c"                    // search game tree for best move
#include "print.c"

/*======================================================================
 * Engine Calls
 *======================================================================*/
int init_engine(void) {
	// "constants" that are initialized at runtime
	init_targets();
	init_psq();
	init_zobrist_keys();

	GLOBAL = (struct FSquid){0};

	// init mutexes
	int o = mtx_init(&GLOBAL.STATS.pv_mut, mtx_plain);
	if (o != thrd_success) return 1;

	// init transposition table
	ASSERT(!GLOBAL.tt);
	GLOBAL.tt = NULL;
	init_tt(12000000);

	return 0;
}

int load_position(const char* fen) {
	ASSERT(fen);

	Position* position = &GLOBAL.pos;
	*position = (Position){0};

	int string_pos = -1;
	int rank = 7;
	int file = 0;
	// loop through fen
	while (1) {
		char c = fen[++string_pos];

		// rank complete
		if (file >= 8) {
			if (rank > 0 && c != '/') return 1;
			if (rank == 0) break;

			file = 0;
			rank--;
			c = fen[++string_pos];
		}

		// select piece type
		Piece_Type pt;
		switch (c) {
			case 'r': pt = BR; break;
			case 'n': pt = BN; break;
			case 'b': pt = BB; break;
			case 'q': pt = BQ; break;
			case 'k': pt = BK; break;
			case 'p': pt = BP; break;
			case 'P': pt = WP; break;
			case 'R': pt = WR; break;
			case 'N': pt = WN; break;
			case 'B': pt = WB; break;
			case 'Q': pt = WQ; break;
			case 'K': pt = WK; break;
			default:
				  if (c < '1' || c > '8') return 1;
				  // handle empty squares
				  file += c - '0';
				  continue;
		}
		// update eval, bitboard, hash
		int sq = rf_to_sq(rank, file);
		update_psq_add(position, pt, sq);
		set_piece(position, pt, sq);
		hash_piece(position, pt, sq);
		file++;
	}

	// set side to move
	char c = fen[++string_pos];
	switch (c) {
		case 'w': 
			position->side_to_move = WHITE; 
			break;
		case 'b': 
			position->side_to_move = BLACK; 
			break;
		default:  
			return 1;
	}

	// set castle rights, expect to be zeroed initially
	string_pos++;
	c = fen[++string_pos];
	while (c != ' ') {
		switch (c) {
			case 'K': set_wk_castle(position); break;
			case 'Q': set_wq_castle(position); break;
			case 'k': set_bk_castle(position); break;
			case 'q': set_bq_castle(position); break;
			case '-': break;
			default: return 1;
		}
		c = fen[++string_pos];
	}

	// set ep square
	c = fen[++string_pos];
	if (c >= 'a' && c <= 'h') {
		file = c - 'a';
		c = fen[++string_pos];
		// error if rank is not 1-8
		if (c < '1' || c > '8') return 1;
		rank = c - '1';
		set_ep_active(position);
		set_ep_square(position, rf_to_sq(rank, file));
	} else if (c == '-') {
		clear_ep_active(position);
	} else {
		return 1;
	}

	// get halfmove clock
	string_pos+=2;
	int num_len = 0;
	c = fen[string_pos];
	if (c < '0' || c > '9') return 1;
	// find length of halfmove ascii number
	while (c >= '0' && c <= '9') c = fen[string_pos + ++num_len];

	int halfmove_sum = 0;
	for (;num_len > 0; num_len--) {
		int mult = 1;
		for(int i = 0; i < num_len - 1; i++) mult *= 10;
		halfmove_sum += mult * (fen[string_pos++] - '0');
	}
	set_halfmoves(position, halfmove_sum);

	// get fullmove clock
	if (c != ' ') return 1;
	string_pos++;

	num_len = 0;
	c = fen[string_pos];
	if (c < '0' || c > '9') return 1;
	// find length of halfmove ascii number
	while (c >= '0' && c <= '9') c = fen[string_pos + ++num_len];

	int fullmove_sum = 0;
	for (;num_len > 0; num_len--) {
		int mult = 1;
		for(int i = 0; i < num_len - 1; i++) mult *= 10;
		fullmove_sum += mult * (fen[string_pos++] - '0');
	}
	position->fullmoves = fullmove_sum;

	// init color_boards
	Bitboard white_pieces = 0u;
	Bitboard black_pieces = 0u;
	Piece_Type pt;
	for (pt = WP; pt < BP; pt++) {
		white_pieces |= position->piece_boards[pt];
	}
	for (pt = BP; pt <= BK; pt++) {
		black_pieces |= position->piece_boards[pt];
	}

	// init extra bitboards
	position->color_boards[WHITE] = white_pieces;
	position->color_boards[BLACK] = black_pieces;
	position->occupied_board = white_pieces | black_pieces;

	hash_state(position);
	return 0;
}

int search_async(void) {
	GLOBAL.HALT = 0;
	thrd_t search_thrd;
	int o = thrd_create(
			&search_thrd, 
			(thrd_start_t)iterative_ab_search, 
			NULL);
	if (o != thrd_success) return 1;
	thrd_detach(search_thrd);
	return 0;
}

void stop_search(void) {
	GLOBAL.HALT = 1;
	// wait for search to stop
	while (GLOBAL.SEARCHING);
}

// query info helper to convert Move to AlgMove
static void store_algmove(AlgMove am, Move m) {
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
			case WQ:
			case BQ:
				c = 'q';
				break;
			case WR:
			case BR:
				c = 'r';
				break;
			case WB:
			case BB:
				c = 'b';
				break;
			case WN:
			case BN:
				c = 'n';
				break;
			default:
				ASSERT(0);
				c = ' ';
		}
		am[4] = c;
		am[5] = '\0';
	} else {
		am[4] = '\0';
	}
}

Search_Info query_info() {
	Search_Info si = {0};
	si.depth = GLOBAL.STATS.depth;
	si.nodes = GLOBAL.STATS.nodes;
	si.score = GLOBAL.STATS.score;

	mtx_lock(&GLOBAL.STATS.pv_mut);
	for (int i = 0; i < GLOBAL.STATS.pv.num_moves; i++) {
		store_algmove(si.pv[i], GLOBAL.STATS.pv.moves[i]);
	}
	si.pvc = GLOBAL.STATS.pv.num_moves;
	mtx_unlock(&GLOBAL.STATS.pv_mut);

	return si;
}
