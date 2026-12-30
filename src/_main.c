#include "engine.h"

#include <stdio.h>
#include <time.h>
#include <threads.h>

#define STARTING_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

#define NUM_TEST_POSITIONS 6
#define PRFT1_F "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define PRFT1_D 6
#define PRFT1_R 119060324
#define PRFT2_F "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"
#define PRFT2_D 5
#define PRFT2_R 193690690
#define PRFT3_F "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1 "
#define PRFT3_D 6
#define PRFT3_R 11030083
#define PRFT4_F "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1"
#define PRFT4_D 6
#define PRFT4_R 706045033
#define PRFT5_F "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8"
#define PRFT5_D 5
#define PRFT5_R 89941194
#define PRFT6_F "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10"
#define PRFT6_D 5
#define PRFT6_R 164075551

// benchmark search nps
// return total nodes per second
// pass 1 for verbose output, 0 for minimal
static int search_nps_test(int v)
{
	const char *pos_f[NUM_TEST_POSITIONS] = {
		PRFT1_F,
		PRFT2_F,
		PRFT3_F,
		PRFT4_F,
		PRFT5_F,
		PRFT6_F,
	};

	printf(">Search Benchmark\n");
	printf(">Testing NPS...\n");

	long long total_nodes = 0;
	const double search_time = 2.0;
	for (int i = 0; i < NUM_TEST_POSITIONS; i++)
	{
		init_engine();
		load_position(pos_f[i]);
		printf("--Position %i--\n", i);
		if (v)
			printf("fen %s\n", pos_f[i]);

		struct timespec ts;
		ts.tv_sec = 0;
		ts.tv_nsec = 1000000;
		clock_t t1 = clock();
		search_async();
		while (((double)(clock() - t1) / (double)CLOCKS_PER_SEC) < search_time)
			thrd_sleep(&ts,NULL);
		stop_search();

		double secs = (double)(clock() - t1) / (double)CLOCKS_PER_SEC;
		Search_Info si = query_info();
		total_nodes += si.nodes;
		if (v)
		{
			printf("nodes %llu\n", si.nodes);
			printf("nps %i\n", (int)((double)si.nodes / secs));
		}
	}
	int nps = (int)((double)total_nodes / (search_time * NUM_TEST_POSITIONS));
	printf("total nodes %lli\n", total_nodes);
	printf("nps %i\n", nps);

	return nps;
}

// benchmark search time to depth
// pass 1 for verbose output, 0 for minimal
// return total search time
static double search_to_depth_test(int v)
{
	const char *pos_f[NUM_TEST_POSITIONS] = {
		PRFT1_F,
		PRFT2_F,
		PRFT3_F,
		PRFT4_F,
		PRFT5_F,
		PRFT6_F,
	};

	printf(">Benchmarking search to depth...\n");
	const int depth_goal = 9;
	double total_secs = 0.0;
	for (int i = 0; i < NUM_TEST_POSITIONS; i++)
	{
		load_position(pos_f[i]);
		printf("--Position %i--\n", i);
		if (v)
			printf("fen %s\n", pos_f[i]);

		struct timespec ts;
		ts.tv_sec = 0;
		ts.tv_nsec = 1000000;
		clock_t t1 = clock();
		search_async();
		while (query_info().depth <= depth_goal)
			thrd_sleep(&ts,NULL);
		stop_search();
		double secs = (double)(clock() - t1) / (double)CLOCKS_PER_SEC;
		total_secs += secs;

		if (v)
		{
			printf("depth %i searched in %fs\n", depth_goal, secs);
		}
	}
	printf("\ndepth %i searched in all positions in %fs\n", depth_goal, total_secs);
	return total_secs;
}

// benchmark move generation
// pass 1 for verbose output, 0 for minimal
// return nps or -1 on failure
static int perft_test(int v)
{
	const char *perft_f[NUM_TEST_POSITIONS] = {
		PRFT1_F,
		PRFT2_F,
		PRFT3_F,
		PRFT4_F,
		PRFT5_F,
		PRFT6_F,
	};
	int perft_d[NUM_TEST_POSITIONS] = {
		PRFT1_D,
		PRFT2_D,
		PRFT3_D,
		PRFT4_D,
		PRFT5_D,
		PRFT6_D,
	};
	long long perft_r[NUM_TEST_POSITIONS] = {
		PRFT1_R,
		PRFT2_R,
		PRFT3_R,
		PRFT4_R,
		PRFT5_R,
		PRFT6_R,
	};

	printf(">Perft Test\n");

	double total_secs = 0;
	long long total_nodes = 0;
	for (int i = 0; i < NUM_TEST_POSITIONS; i++)
	{
		printf("--Position %i--\n", i);
		load_position(perft_f[i]);

		clock_t t1 = clock();
		long long nodes = perft(perft_d[i]);
		clock_t t2 = clock();

		total_nodes += nodes;
		double secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
		total_secs += secs;
		int nps = (int)((double)nodes / secs);

		if (nodes != perft_r[i])
		{
			printf("PERFT FAILED!!\n");
			printf("fen %s\n", perft_f[i]);
			printf("depth %d\n", perft_d[i]);
			printf("nodes expected %lli\n", perft_r[i]);
			printf("nodes found %lli\n\n", nodes);
			printf("nps %i\n", nps);
			break;
		}
		else if (v)
		{
			printf("fen %s\n", perft_f[i]);
			printf("depth %i\n", perft_d[i]);
			printf("nodes %lli\n", nodes);
			printf("nps %i\n", nps);
		}

		if (i == NUM_TEST_POSITIONS - 1)
		{
			nps = (int)((double)total_nodes / total_secs);
			printf("PERFT PASSED!!\n");
			printf("total nodes %lli\n", total_nodes);
			printf("nps %i\n\n", nps);
			return nps;
		}
	}
	return -1;
}

int _main(int argc, char **argv)
{
	init_engine();
	// hash_test();
	// perft_test(0);
	// search_to_depth_test(1);
	// search_nps_test(1);


	/*
	   int res[20];
	   for (int i = 0; i < 20; i++) {
	   printf("***Run %i***\n", i + 1);
	   res[i] = perft_test(0);
	   }

	   for (int i = 0; i < 20; i++) {
	   printf("%i\n", res[i]);
	   }

	*/


    // test move making
    load_position("6k1/6p1/6Q1/8/3q4/1qq5/8/7K w - - 0 1");
    while (1) {
        char buff[1024];
        draw_position(buff, 1024);
        printf("%s\n", buff);

        // search for 2 seconds
        search_async();
		struct timespec ts;
		ts.tv_sec = 2;
		ts.tv_nsec = 0;
		thrd_sleep(&ts,NULL);
        stop_search();
        
        // print search result
        Search_Info si = query_info();
        printf("depth %i score %i nodes %llu nps %i ", si.depth, si.score, si.nodes, (int)(si.nodes / ts.tv_sec));

        printf("pv ");
        for (int i = 0; i < si.pvc; i++)
        {
            printf("%s ", si.pv[i]);
        }
        printf("\n");

        // get move input
        AMove move;
        if (!gets_s(move, 6)) continue;
        man_make_move(move);
    }


	return 0;

	// test game loop!!! yayyyyy
	while (1)
	{
		char fen[500];
		gets(fen);

		load_position(fen);

		int ms;
		char disc;
		scanf("%i%c", &ms, &disc);

		search_async();
		clock_t t1 = clock();
		clock_t interval = t1;

		while (1)
		{
			clock_t t2 = clock();
			double secs = (double)(t2 - t1) / (double)CLOCKS_PER_SEC;
			if (secs * 1000.0 > ms)
				break;
			if ((double)(t2 - interval) / (double)CLOCKS_PER_SEC * 1000.0 > 500)
			{
				interval = t2;
				Search_Info si = query_info();
				printf("depth %i score %i nodes %llu nps %i ", si.depth, si.score, si.nodes, (int)(si.nodes / secs));

				printf("pv ");
				for (int i = 0; i < si.pvc; i++)
				{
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
		for (int i = 0; i < si.pvc; i++)
		{
			printf("%s ", si.pv[i]);
		}
		printf("\n");
	}
}
