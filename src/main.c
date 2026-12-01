#include "engine.h"

#include <stdio.h>

#define STARTING_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

int main(int argc, char** argv) {
	init_engine();
	load_position(STARTING_FEN);
	search_async();

	int cmd;
	while (1) {
		scanf("%i", &cmd);
		if (cmd)
			break;
	}

	AlgMove m;
	stop_search(m);
	// printf("%s\n", m);
}
