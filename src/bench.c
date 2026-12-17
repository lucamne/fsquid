/*======================================================================
 * Benchmark
 *
 * engine benchmarking and validation
 *======================================================================*/

// recursively walk down legal moves of game tree starting at position pos
// return the number of positions found
static long long rcrsv_perft(Position* pos, int depth) {
	if (!depth) return 1;
	Move move_list[MOVE_LIST_SIZE];
	int move_count = gen_pseudo_moves(move_list, pos);

	long long node_count = 0;
	for (int i = 0; i < move_count; i++) {
		Position temp_pos = *pos;
		if (make_move(&temp_pos, move_list[i]))
			continue;

		if (depth == 1)
			node_count++;
		else
			node_count += rcrsv_perft(&temp_pos, depth - 1);
	}
	return node_count;
}
