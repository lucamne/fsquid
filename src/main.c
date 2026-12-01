#include "engine.h"

#include <stdio.h>
#include <time.h>

#define STARTING_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define TEST "r2qr1k1/p2b1ppp/2p5/3p4/3N4/2Q5/PPP2PPP/2B1R1K1 w - - 1 15"

int main(int argc, char** argv) {
	init_engine();
	load_position(STARTING_FEN);

	int ms;
	scanf("%i", &ms);

	search_async();
	clock_t t1 = clock();
	clock_t interval = t1;

	while (1) {
		clock_t t2 = clock();
		double secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
		if (secs * 1000.0 > ms) break;
		if ((double)(t2 - interval) / (double)CLOCKS_PER_SEC * 1000.0 > 350) {
			interval = t2;
			Search_Info si = query_info();
			printf("depth:%i nodes:%llu nps:%i score:%i\n", si.depth, si.nodes, (int)(si.nodes / secs), si.score);
		}
	}
	stop_search();
	// printf("%s\n", m);
}
