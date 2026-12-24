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

// prevent inlining in profile build
#ifdef PROFILE
#ifdef WINDOWS
#define NOINLINE __declspec(noinline) 
#else
#define NOINLINE
#endif
#else
#define NOINLINE
#endif

typedef uint64_t U64, Bitboard, Hash;
typedef uint32_t U32;

#define NUM_SQUARES 64
#define NUM_FILES   8
#define NUM_RANKS   8
#define NUM_COLORS  2
#define WHITE       0u
#define BLACK       1u

#define COLOR_OFFSET             6           // int difference between colors
#define NUM_PIECE_TYPES          12
#define NUM_PIECE_TYPES_PER_SIDE 6
typedef enum {
	WP = 0, WN, WB, WR, WQ, WK, 
	BP, BN, BB, BR, BQ, BK} Piece_Type;

typedef struct {
	// bitboard index to square mapping is provided in square_mapping.xlsx

	Bitboard piece_boards[NUM_PIECE_TYPES];  // piece locations
	Bitboard color_boards[NUM_COLORS];       // union of white/black locations
	Bitboard occupied_board;                 // union of all locations

	unsigned char ep_act;                    // is en passant square active
	unsigned char ep_sqr;                    // en passant square
	unsigned char castle_rights;             // who can castle and where (bitfield)
	unsigned char halfmoves; 
	unsigned char side_to_move;

	int fullmoves; 
	Hash hash;                               // unique(ish) position hash
	
	// updated by make_move()
	int psq_mg;                              // middlegame piece square eval 
	int psq_eg;                              // endgame piece square eval
	int gamephase;                           // current game phase
} Position;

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

// transposition table entry node type
typedef enum {
	EMPTY_ENTRY = 0,               // TT_Entry is not set
	PV_NODE,
	ALL_NODE, 
	CUT_NODE
} TTNode_Type;

// transposition table entry
typedef struct {
	Hash hash;                     // position hash
	unsigned char node_type;       // see TTNode_Type defines
	unsigned char depth;           // depth to search of position
	int score;                     // position eval
	Move best_move;                // best move in position, 0 if none
} TT_Entry;

// principle search variation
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

// records position history for draws by repetition checking
#define MAX_HALFMOVES 100          // max halfmoves before positions is a draw
typedef struct {
	U64 positions[MAX_HALFMOVES];
	int num_positions;
} History;

struct FSquid {
	Position pos;                  // current position
    History hist;                  // history of positions
	mtx_t pos_mut;                 // position mutex
	mtx_t hist_mut;                // history mutex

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
// out: 0=success, 1=error
static int init_mut(void) {
    int o = 0;
	o |= mtx_init(&GLOBAL.STATS.pv_mut, mtx_plain) == thrd_error;
	o |= mtx_init(&GLOBAL.pos_mut, mtx_plain)      == thrd_error;
	o |= mtx_init(&GLOBAL.hist_mut, mtx_plain)     == thrd_error;
	return o;
}

// block thread while waiting to lock GLOBAL.pos
// out: 0=success, 1=error
static int lock_position(void) { 
	return mtx_lock(&GLOBAL.pos_mut) == thrd_error;
}

// unlock GLOBAL.pos
// out: 0=success, 1=error
static int unlock_position(void) {
	return mtx_unlock(&GLOBAL.pos_mut) == thrd_error;
}

// block thread while waiting to lock GLOBAL.hist
// out: 0=success, 1=error
static int lock_history(void) { 
	return mtx_lock(&GLOBAL.hist_mut) == thrd_error;
}

// unlock GLOBAL.hist
// out: 0=success, 1=error
static int unlock_history(void) {
	return mtx_unlock(&GLOBAL.hist_mut) == thrd_error;
}

// block thread while waiting to lock GLOBAL.STATS.pv
// out: 0=success, 1=error
static int lock_pv(void) { 
	return mtx_lock(&GLOBAL.STATS.pv_mut) == thrd_error;
}

// unlock GLOBAL.STATS.pv
// out: 0=success, 1=error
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
#include "bit.c"                       // bitwise utilities
#include "zobrist.c"                   // zobrist keys for hashing
#include "eval.c"                      // evaluation tools
#include "position.c"                  // position helpers
#include "target.c"                    // precomputed target tables
#include "move.c"                      // move generation and move making
#include "tt.c"                        // transposition table helpers
#include "search.c"                    // search game tree for best move
#include "bench.c"                     // benchmarking tools

/*======================================================================
 * Engine Calls
 *======================================================================*/
int init_engine(void) {
	// "constants" that are initialized at runtime
	init_targets();
	init_psq();
	init_zobrist_keys();

	// init global state
	GLOBAL = (struct FSquid){0};
	if (init_mut()) return 1;

	// init transposition table
	ASSERT(!GLOBAL.tt);
	GLOBAL.tt = NULL;
	init_tt(75000000);

	// load starting position
	const char* start_fen = 
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
	if (load_position(start_fen)) return 1;
	return 0;
}

int load_position(const char* fen) {
    // update position
	Position p = {0};
	if (load_position_from_fen(&p, fen)) return 1;
	if (lock_position())                 return 1;
	GLOBAL.pos = p;
	if (unlock_position())               return 1;

    // clear history
	if (lock_history())                 return 1;
    GLOBAL.hist.num_positions = 0;
	if (unlock_history())               return 1;
	return 0;
}

int draw_position(char* buffer, int size) {
	if (lock_position()) return 0;
	Position p = GLOBAL.pos;
	if (unlock_position()) return 0;
    return draw_position_in_buffer(&p, buffer, size);
}

int man_make_move(AMove move) {
    ASSERT(move);

    // copy position and current hash
	if (lock_position())   return 1;
	Position p = GLOBAL.pos;
    Hash h = p.hash;
	if (unlock_position()) return 1;

    // make move on copied position
    if (manual_make_move(&p, move)) 
        return 1;

    // copy updated position to global state
	if (lock_position())   return 1;
	GLOBAL.pos = p;
	if (unlock_position()) return 1;

    // add previous position hash to history
	if (lock_history())   return 1;
    GLOBAL.hist.positions[GLOBAL.hist.num_positions++] = h;
	if (unlock_history()) return 1;
    return 0;
}

long long perft(int depth) {
	if (lock_position()) return -1;
	Position pos = GLOBAL.pos;
	if (unlock_position()) return -1;
	return rcrsv_perft(&pos, depth);
}

int search_async(void) {
	if (GLOBAL.SEARCHING) return 1;
	GLOBAL.HALT = 0;

	// start search thread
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

	if (lock_pv()) return si;
	for (int i = 0; i < GLOBAL.STATS.pv.num_moves; i++) {
		move_to_amove(si.pv[i], GLOBAL.STATS.pv.moves[i]);
	}
	si.pvc = GLOBAL.STATS.pv.num_moves;
	unlock_pv();

	return si;
}

int query_side_to_move(void) {
	if (lock_position())   return -1;
	int side = GLOBAL.pos.side_to_move;
	if (unlock_position()) return -1;
    return side;
}
