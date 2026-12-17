#include <stdlib.h>

/*======================================================================
 * Transposition Table
 *
 * A hash table which stores information about seen positions to save
 * computation if they are seen again.
 *======================================================================*/

// init global shared transposition table of size <= max_bytes
// table will always have at least one entry
// zero all entries, can be called again to wipe and adjust table size
static void init_tt(U64 max_bytes) {
	// free previous transposition table
	if (GLOBAL.tt) free(GLOBAL.tt);

	U64 max_entries = max_bytes / sizeof(TT_Entry);

	// find largest n where 2^n <= max_entries
	// n-1 = number of bits in hash key, 2^(n-1) = hash table entries
	unsigned int n = 0;
	while (((U64)1u << ++n) <= max_entries);
	U64 t_size = (U64)1u << (n - 1);

	GLOBAL.tt      = calloc(t_size, sizeof(TT_Entry));
	GLOBAL.tt_size = (int)t_size;
	GLOBAL.tt_key  = t_size - 1u;
}

// query pointer to entry, return NULL if none found
static const TT_Entry* query_tt(Hash hash) {
	ASSERT((hash & GLOBAL.tt_key) < GLOBAL.tt_size);
	TT_Entry* tte = GLOBAL.tt + (hash & GLOBAL.tt_key);

	if (tte->hash == hash) return tte;
	return NULL;
}

static void tt_add(Hash hash, TTNode_Type nt, int depth, int score, Move m) {
	ASSERT((hash & GLOBAL.tt_key) < GLOBAL.tt_size);
	GLOBAL.tt[hash & GLOBAL.tt_key] = (TT_Entry) {
		hash, 
		(unsigned char)nt, 
		(unsigned char)depth, 
		score, 
		m};
}
