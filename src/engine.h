#ifndef ENGINE_H
#define ENGINE_H
/*
 * engine.h
 *
 * Engine interface. Provides calls to use engine.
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
	int nps;        // nodes searched per second
	int depth;      // search depth in plies
	int nodes;      // total nodes searched
	int eval;       // centipawn score from side to move's perspective
	AlgMove pv[99]; // current best variation
	int pvc;	// number of moves in best variation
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

int is_search_running(void);
// return true iff search is running

Search_Info query_info(void);
// get info about running search
// output will be zeroed if search is not running

void stop_search(AlgMove move);
// stop search and populate move with the bestmove
// move will be returned in long algebraic notation and null terminated
// at least 6 bytes must be allocatd for move

#endif
