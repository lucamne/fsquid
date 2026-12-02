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
typedef char AlgMove[6];

// information gathered during search
typedef struct {
	int depth;                     // search depth in plies
	unsigned long long nodes;      // total nodes searched
	int score;                     // centipawn score engine perspective
	AlgMove pv[50];                // current best variation
	int pvc;	               // number of moves in best variation
} Search_Info;

/*======================================================================
 * Engine Calls
 *======================================================================*/
int init_engine(void);
// initialize engine

int load_position(const char* fen);
// load a position from a null terminated fenstring
// return 0 on success, 1 on failure

int search_async(void);
// start searching on loaded position
// return 0 if search started succesfully, otherwise return 1

Search_Info query_info(void);
// get info about running search
// stats are zeroed during initialization and when search starts

void stop_search(void);
// stop async search

#endif
