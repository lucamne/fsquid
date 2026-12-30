/*======================================================================
 * Transposition Table
 *
 * A hash table which stores information about seen positions to save
 * computation if they are seen again.
 *======================================================================*/
#include <stdlib.h>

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

// transposition table
typedef struct {
	TT_Entry* tt;                  // transposition table
	int tt_size;                   // transposition table size
	Hash tt_key;                   // usage: hash & key = table index
} TTable;

// initialize a transposition table of size <= max_bytes
// table will always have at least one entry
// this function allocates memory
// TODO resize/free ttable functions
//
// out: 0=success,1=failure(no mem allocated)
static int init_tt(TTable* ttable, U64 max_bytes) {
    if (!ttable) return 1;

	U64 max_entries = max_bytes / sizeof(TT_Entry);

	// find largest n where 2^n <= max_entries
	// n-1 = number of bits in hash key, 2^(n-1) = hash table entries
	unsigned int n = 0;
	while (((U64)1u << ++n) <= max_entries);
	U64 t_size = (U64)1u << (n - 1);

	ttable->tt_size = (int)t_size;
	ttable->tt_key  = t_size - 1u;
	ttable->tt      = calloc(t_size, sizeof(TT_Entry));
    if (!ttable->tt) return 1;

    return 0;
}

// query pointer to entry, return NULL if none found
static const TT_Entry* query_tt(const TTable* tt, Hash hash) {
	ASSERT((hash & tt->tt_key) < tt->tt_size);
	TT_Entry* tte = tt->tt + (hash & tt->tt_key);

	if (tte->hash == hash) return tte;
	return NULL;
}

static void tt_add(TTable* tt, Hash hash, TTNode_Type nt, int depth, int score, Move m) {
	ASSERT((hash & tt->tt_key) < tt->tt_size);
	tt->tt[hash & tt->tt_key] = (TT_Entry) {
		hash, 
		(unsigned char)nt, 
		(unsigned char)depth, 
		score, 
		m};
}
