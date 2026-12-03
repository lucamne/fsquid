/*======================================================================
 * Debug
 *
 * testing code
 *======================================================================*/
void print_moves(Move* move_list, int move_count) {
	for (int i = 0; i < move_count; i++) {
		Move m = move_list[i];

		int src = (int)get_move_src(m);
		int dest = (int)get_move_dest(m);

		char src_file = (char)sq_to_file(src) + 'a';
		char src_rank = (char)sq_to_rank(src) + '1';

		char dest_file = (char)sq_to_file(dest) + 'a';
		char dest_rank = (char)sq_to_rank(dest) + '1';

		printf("\n%i   %c%c->%c%c", 
				i,
				src_file, 
				src_rank, 
				dest_file, 
				dest_rank);
	}
}

// test hash is the same for identical positions
// this will break if move ordering changes
#define HASH_TEST_END_FEN "Qnbq1rk1/p1p2ppp/5n2/2bpp3/8/3BPN2/1PPP1PPP/RNBQ1RK1 w - d6 0 10"
#define HASH_TEST_START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
void hash_test(void) {
	Position p = {0};
	load_position_from_fen(&p, HASH_TEST_END_FEN);
	U64 hash0 = p.hash;

	p = (Position){0};
	load_position_from_fen(&p, HASH_TEST_START_FEN);

	// very fragile move index list
	int mis[18] = {
		1, 8, 14, 21, 14, 16, 0, 32, 0, 27, 
		9, 28, 22, 26, 18, 28, 42, 4
	};

	Move ml[MOVE_LIST_SIZE];
	for (int i = 0; i < 18; i++) {
		gen_pseudo_moves(ml, &p);
		make_move(&p, ml[mis[i]]);
	}
	// print_position(&p);

	U64 hash1 = p.hash;

	if (hash1 == hash0)
		printf("hash test passed!!\n");
	else 
		printf("hash test failed!!\n");
}
