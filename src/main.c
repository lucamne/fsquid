#include "engine.h"

#include <stdio.h>
#include <time.h>

#define STARTING_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

#define PRFT1_F "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define PRFT1_D 6
#define PRFT1_R 119060324

int main(int argc, char** argv) {
	init_engine();

	clock_t t1, t2;
	int total_secs = 0;
	double secs = 0;
	int nps = 0;
	long long total_nodes = 0;
	long long nodes = 0;

	load_position(PRFT1_F);
	t1 = clock();
	nodes = perft(PRFT1_D);
	t2 = clock();
	secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
	nps = (int)((double)nodes / secs);

	if (nodes != PRFT1_R) {
		printf("\nPERFT FAILED!!\n");
		printf("fen %s\n", PRFT1_F);
		printf("depth %d\n", PRFT1_D);
		printf("nodes expected %lli\n", PRFT1_R);
		printf("nodes found %lli\n\n", nodes);
		printf("nps %i\n\n", nps);
	} else {
		printf("\nPERFT PASSED!!\n");
		printf("fen %s\n", PRFT1_F);
		printf("depth %i\n", PRFT1_D);
		printf("nodes found %lli\n", nodes);
		printf("nps %i\n\n", nps);
	}



	/*
	 * test game loop!!! yayyyyy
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
	*/
}
