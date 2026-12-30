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
	unsigned char castle_rights;             // who can castle and where 
                                             // (bitfield)
	unsigned char halfmoves; 
	unsigned char side_to_move;

	int fullmoves; 
	Hash hash;                               // unique(ish) position hash
	
	// updated by make_move()
	int psq_mg;                              // middlegame piece square eval 
	int psq_eg;                              // endgame piece square eval
	int gamephase;                           // current game phase
} Position;

// records position history for draws by repetition checking
#define MAX_HALFMOVES 100             // max halfmoves before positions is a draw
typedef struct {
	U64 positions[MAX_HALFMOVES + 1]; // +1 because engine adds moves to history
                                      // before checking halfmove draw limit
	int num_positions;
} History;

/*======================================================================
 * Global Storage
 *
 * Data structures that are accessible to main and search threads.
 * The main thread updates these structures based on user input. Search
 * threads search using these structures.
 *======================================================================*/
struct {
    Position position;                 // current position to search
    History  history;                  // current history to search with
    atomic_uchar lock;                 // used for a spinlock
} GLOBAL_STORAGE;

// engage spinlock
static void lock_global_storage(void) {
    while (atomic_fetch_or(&GLOBAL_STORAGE.lock, 1u));
}

// release spinlock
static void unlock_global_storage(void) {
    GLOBAL_STORAGE.lock = 0;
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
#include "ftime.c"                     // timing utilities
#include "search.c"                    // search game tree for best move
#include "bench.c"                     // benchmarking tools
#include "main.c"                      // main control loop and input handling
