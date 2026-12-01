/*======================================================================
 * Print
 *
 * functions to print non uci info to stdout
 * mostly for debugging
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
