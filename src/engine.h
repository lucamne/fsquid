#ifndef ENGINE_H
#define ENGINE_H
/*
 * engine.h
 *
 * A bare-bones chess engine.
 *
 * Author: Luca
 * Created: 2026/11/30
 */

/*======================================================================
 * Public Types
 *======================================================================*/
// move in long algebraic notation
typedef char AMove[6];

// information gathered during search
typedef struct {
	int depth;                     // search depth in plies
	unsigned long long nodes;      // total nodes searched
	int score;                     // centipawn score engine perspective
	AMove pv[50];                  // current best variation
	int pvc;	               // number of moves in best variation
} Search_Info;

/*======================================================================
 * Engine Calls
 *======================================================================*/
int init_engine(void);
// initialize engine
// loads up the start position

int load_position(const char* fen);
// load a position from a null terminated fenstring
// return 0 on success, 1 on failure

long long perft(int depth);
// walk all legal nodes starting from loaded position
// return total nodes traversed, return -1 on failure

int search_async(void);
// start searching on loaded position
// return 0 if search started succesfully, otherwise return 1

void stop_search(void);
// stop async search

Search_Info query_info(void);
// thread safe
// get info about running search
// stats are zeroed during initialization and when search starts

void hash_test(void);
// temporary code to verifying hashing works

#endif
