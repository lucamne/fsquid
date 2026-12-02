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
	mtx_t pos_mut;                 // position mutex
	TT_Entry* tt;                  // transposition table
	int tt_size;                   // transposition table size
	Hash tt_key;                   // usage: hash & key = table index
	atomic_char HALT;              // flag to halt search
	atomic_char SEARCHING;         // flag indicating search is running
	Search_Stats STATS;            // stats from current or last search
} GLOBAL;

/*======================================================================
 * Mutexes
 *
 * functions to handle mutexes for global memory
 *======================================================================*/
// initialize global state mutexes
// return 1 on error, return 0 on success
static int init_mut(void) {
	int o = mtx_init(&GLOBAL.STATS.pv_mut, mtx_plain) == thrd_error;
	o |= mtx_init(&GLOBAL.pos_mut, mtx_plain) == thrd_error;
	return o;
}

// block thread while waiting to lock GLOBAL.pos
// return 1 on error, return 0 on success
static int lock_position(void) { 
	return mtx_lock(&GLOBAL.pos_mut) == thrd_error;
}

// unlock GLOBAL.pos
// return 1 on error, return 0 on success
static int unlock_position(void) {
	return mtx_unlock(&GLOBAL.pos_mut) == thrd_error;
}

// block thread while waiting to lock GLOBAL.STATS.pv
// return 1 on error, return 0 on success
static int lock_pv(void) { 
	return mtx_lock(&GLOBAL.STATS.pv_mut) == thrd_error;
}

// unlock GLOBAL.STATS.pv
// return 1 on error, return 0 on success
static int unlock_pv(void) {
	return mtx_unlock(&GLOBAL.STATS.pv_mut) == thrd_error;
}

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
	if (init_mut()) return 1;

	// init transposition table
	ASSERT(!GLOBAL.tt);
	GLOBAL.tt = NULL;
	init_tt(12000000);

	return 0;
}

int load_position(const char* fen) {
	Position p = {0};
	if (load_position_from_fen(&p, fen))
		return 1;

	lock_position();
	GLOBAL.pos = p;
	unlock_position();

	return 0;
}

static unsigned long long rcrsv_perft(Position* position, int depth) {
	if (!depth) return 1;
	Move move_list[MOVE_LIST_SIZE];
	int move_count = gen_pseudo_moves(move_list, position);

	unsigned long long node_count = 0;
	for (int i = 0; i < move_count; i++) {
		Position temp_pos = *position;
		if (make_move(&temp_pos, move_list[i]))
			continue;
		if (depth == 1)
			node_count++;
		else
			node_count += rcrsv_perft(&temp_pos, depth - 1);
		// unmake_move(position, move_list[i]);
	}
	return node_count;
}

unsigned long long perft(int depth) {
	lock_position();
	Position pos = GLOBAL.pos;
	unlock_position();
	return rcrsv_perft(&pos, depth);
}

int search_async(void) {
	if (GLOBAL.SEARCHING) return 1;
	GLOBAL.HALT = 0;

	// start thread
	thrd_t search_thrd;
	int o = thrd_create(
			&search_thrd, 
			(thrd_start_t)iterative_ab_search, 
			NULL);
	if (o != thrd_success) return 1;
	thrd_detach(search_thrd);

	GLOBAL.SEARCHING = 1;
	return 0;
}

void stop_search(void) {
	GLOBAL.HALT = 1;
	// wait for search to stop
	while (GLOBAL.SEARCHING);
}

Search_Info query_info() {
	Search_Info si = {0};
	si.depth = GLOBAL.STATS.depth;
	si.nodes = GLOBAL.STATS.nodes;
	si.score = GLOBAL.STATS.score;

	lock_pv();
	for (int i = 0; i < GLOBAL.STATS.pv.num_moves; i++) {
		move_to_amove(si.pv[i], GLOBAL.STATS.pv.moves[i]);
	}
	si.pvc = GLOBAL.STATS.pv.num_moves;
	unlock_pv();

	return si;
}
