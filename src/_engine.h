#ifndef ENGINE_H
#define ENGINE_H
/*
 * engine.h
 *
 * Chess engine interface. 
 *
 * The exposed calls are minimal.
 * It is up to the caller to make decisions about how long
 * to search and when to output information.
 *
 * Author: Luca
 * Modified: 2026/12/17
 */

/*======================================================================
 * Public Types
 *======================================================================*/
typedef char AMove[6];             // move in long algebraic notation

// info and statistics gathered during search
typedef struct {
	int depth;                     // search depth in plies
	unsigned long long nodes;      // total nodes searched
	int score;                     // centipawn score engine perspective
	AMove pv[50];                  // current best variation
	int pvc;	                   // number of moves in best variation
} Search_Info;

/*======================================================================
 * Engine Calls
 *======================================================================*/
int init_engine(void);
// initialize engine and load starting position
// out: 0=success, 1=error

int load_position(const char* fen);
// load a position from a null terminated fenstring
// out: 0=success, 1=error
//
// any active search will continue searching the unmodified position
// restarting the search will then search the new position

int draw_position(char* buffer, int size);
// populate a buffer with an ascii drawing of the loaded position
// the resulting string will be null terminated
// if the buffer is too small, the position drawing will be incomplete
// out: number of characters written to buffer not inluding null-term char

int man_make_move(AMove move);
// make the move described in long algebraic notation by move
// move MUST be null-terminated
// out: 0=move applied, 1=failed to make move
//
// any active search will continue searching the unmodified position
// restarting the search will then search the new position

long long perft(int depth);
// walk all legal nodes starting from loaded position
// out: nodes traversed, -1=error

int search_async(void);
// start asynchronously searching loaded position
// out: 0=success, 1=error

void stop_search(void);
// stop async search

Search_Info query_info(void);
// thread safe
// get info about running search
// stats are zeroed during initialization and when search starts

int query_side_to_move(void);
// return side to move of current position
// 0=white, 1=black, -1=error
// TODO I don't like this, need to consider new architecture

#endif
