#include "engine.h"

#include <stdio.h>
#include <time.h>

#define STARTING_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define TEST "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1"

int main(int argc, char** argv) {
	init_engine();

	while (1) {
		char fen[500];
		gets(fen);

		load_position(fen);


		int ms;
		char disc;
		scanf("%i%c", &ms, &disc);

		search_async();
		clock_t t1 = clock();
		clock_t interval = t1;

		while (1) {
			clock_t t2 = clock();
			double secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
			if (secs * 1000.0 > ms) 
				break;
			if ((double)(t2 - interval) / (double)CLOCKS_PER_SEC * 1000.0 > 500) {
				interval = t2;
				Search_Info si = query_info();
				printf("depth %i score %i nodes %llu nps %i ", si.depth, si.score, si.nodes, (int)(si.nodes / secs));

				printf("pv ");
				for (int i = 0; i < si.pvc; i++) {
					printf("%s ", si.pv[i]);
				}
				printf("\n");
			}
		}
		stop_search();

		clock_t t2 = clock();
		double secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
		Search_Info si = query_info();
		printf("depth %i score %i nodes %llu nps %i ", si.depth, si.score, si.nodes, (int)(si.nodes / secs));

		printf("pv ");
		for (int i = 0; i < si.pvc; i++) {
			printf("%s ", si.pv[i]);
		}
		printf("\n");
	}
}
