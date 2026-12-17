/*======================================================================
 * Targets
 *
 * Provide precomputed bitboard targets of each piece at each square
 *======================================================================*/
// use to compute sliding piece rays
typedef enum { 
    POS_RAY = 0, 
    NEG_RAY 
} Ray_Dir;

typedef struct {
	Bitboard ray_mask;			            // all possible ray targets
	Bitboard quiet_targets[NUM_SQUARES];	// quiet targetes indexed by first blocker
	Bitboard capture_target[NUM_SQUARES];	// possible capture target indexed by first blocker
	Ray_Dir dir;				            // ray direction (+/-)
} Ray_Targets;

// disjoint target arrays
static Bitboard KNIGHT_TARGETS[NUM_SQUARES];
static Bitboard KING_TARGETS[NUM_SQUARES];
static Bitboard PAWN_QUIET_TARGETS[NUM_COLORS][NUM_SQUARES];
static Bitboard PAWN_CAPTURE_TARGETS[NUM_COLORS][NUM_SQUARES];
// sliding (ray) target arrays
static Ray_Targets RAY_UP[NUM_SQUARES];
static Ray_Targets RAY_DOWN[NUM_SQUARES];
static Ray_Targets RAY_LEFT[NUM_SQUARES];
static Ray_Targets RAY_RIGHT[NUM_SQUARES];
static Ray_Targets RAY_UP_LEFT[NUM_SQUARES];
static Ray_Targets RAY_UP_RIGHT[NUM_SQUARES];
static Ray_Targets RAY_DOWN_LEFT[NUM_SQUARES];
static Ray_Targets RAY_DOWN_RIGHT[NUM_SQUARES];

static Bitboard get_king_targets(int src) {
	ASSERT(is_valid_square(src));
	return KING_TARGETS[src];
}

static Bitboard get_knight_targets(int src) {
	ASSERT(is_valid_square(src));
	return KNIGHT_TARGETS[src];
}

static Bitboard get_pawn_capture_targets(int color, int src) {
	ASSERT(is_valid_square(src));
	ASSERT(color == WHITE || color == BLACK);
	return PAWN_CAPTURE_TARGETS[color][src];
}

static Bitboard get_pawn_quiet_targets(int color, int src) {
	ASSERT(is_valid_square(src));
	ASSERT(color == WHITE || color == BLACK);
	return PAWN_QUIET_TARGETS[color][src];
}

static const Ray_Targets* get_ray_up(int src) {
	ASSERT(is_valid_square(src));
	return RAY_UP + src;
}

static const Ray_Targets* get_ray_down(int src) {
	ASSERT(is_valid_square(src));
	return RAY_DOWN + src;
}

static const Ray_Targets* get_ray_left(int src) {
	ASSERT(is_valid_square(src));
	return RAY_LEFT + src;
}

static const Ray_Targets* get_ray_right(int src) {
	ASSERT(is_valid_square(src));
	return RAY_RIGHT + src;
}

static const Ray_Targets* get_ray_up_left(int src) {
	ASSERT(is_valid_square(src));
	return RAY_UP_LEFT + src;
}

static const Ray_Targets* get_ray_up_right(int src) {
	ASSERT(is_valid_square(src));
	return RAY_UP_RIGHT + src;
}

static const Ray_Targets* get_ray_down_left(int src) {
	ASSERT(is_valid_square(src));
	return RAY_DOWN_LEFT + src;
}

static const Ray_Targets* get_ray_down_right(int src) {
	ASSERT(is_valid_square(src));
	return RAY_DOWN_RIGHT + src;
}

static void init_king_targets(void) {
	// left shifts
	const int ur = 9;
	const int u  = 8;
	const int ul = 7;
	const int r  = 1;
	// right shifts
	const int l  = 1;
	const int dr = 7;
	const int d  = 8;
	const int dl = 9;

	for (int s = 0; s < NUM_SQUARES; s++) {
		int file = sq_to_file(s);
		int rank = sq_to_rank(s);

		Bitboard t = 0u;
		const Bitboard b = (Bitboard)1u << s;

		if (rank <= 6 && file <= 6) t |= b << ur;
		if (rank <= 6) 			    t |= b << u;
		if (rank <= 6 && file >= 1) t |= b << ul;
		if (file <= 6) 			    t |= b << r;

		if (file >= 1) 			    t |= b >> l;
		if (rank >= 1 && file <= 6) t |= b >> dr;
		if (rank >= 1) 			    t |= b >> d;
		if (rank >= 1 && file >= 1) t |= b >> dl;

		KING_TARGETS[s] = t;
	}
}

static void init_knight_targets(void) {
	// left shifts
	const int u2_r1 = 17;
	const int u2_l1 = 15;
	const int u1_r2 = 10;
	const int u1_l2 = 6;
	// right shifts
	const int d1_r2 = 6;
	const int d1_l2 = 10;
	const int d2_r1 = 15;
	const int d2_l1 = 17;

	for (int s = 0; s < NUM_SQUARES; s++) {
		int file = sq_to_file(s);
		int rank = sq_to_rank(s);

		Bitboard t = 0u;
		const Bitboard b = (Bitboard)1u << s;

		if (rank <= 5 && file <= 6) t |= b << u2_r1;
		if (rank <= 5 && file >= 1) t |= b << u2_l1;
		if (rank <= 6 && file <= 5) t |= b << u1_r2;
		if (rank <= 6 && file >= 2) t |= b << u1_l2;

		if (rank >= 1 && file <= 5) t |= b >> d1_r2;
		if (rank >= 1 && file >= 2) t |= b >> d1_l2;
		if (rank >= 2 && file <= 6) t |= b >> d2_r1;
		if (rank >= 2 && file >= 1) t |= b >> d2_l1;

		KNIGHT_TARGETS[s] = t;
	}
}

static void init_pawn_targets(void) {
	// left shifts
	const int u2 = 16;
	const int ur = 9;
	const int u  = 8;
	const int ul = 7;
	// right shifts
	const int d2 = 16;
	const int dl = 9;
	const int d  = 8;
	const int dr = 7;

	for (int s = 0; s < NUM_SQUARES; s++) {
		int file = sq_to_file(s);
		int rank = sq_to_rank(s);

		Bitboard w_cap_t   = 0u;
		Bitboard w_quiet_t = 0u;
		Bitboard b_cap_t   = 0u;
		Bitboard b_quiet_t = 0u;
		const Bitboard b   = (Bitboard)1u << s;

		// captures are populated for 1st and 8th ranks because
		// they are used for checking king safety, otherwise
		// there should never be a pawn on the 1st or 8th rank

		// white pawns
		if (rank == 1) 				             w_quiet_t |= b << u2;
		if (rank >= 1 && rank <= 6) 		     w_quiet_t |= b << u;
		if (rank >= 0 && rank <= 6 && file <= 6) w_cap_t   |= b << ur;
		if (rank >= 0 && rank <= 6 && file >= 1) w_cap_t   |= b << ul;

		PAWN_CAPTURE_TARGETS[WHITE][s] = w_cap_t;
		PAWN_QUIET_TARGETS[WHITE][s]   = w_quiet_t;

		// black pawns
		if (rank == 6)				             b_quiet_t |= b >> d2;
		if (rank <= 6 && rank >= 1)		         b_quiet_t |= b >> d;
		if (rank <= 7 && rank >= 1 && file <= 6) b_cap_t   |= b >> dr;
		if (rank <= 7 && rank >= 1 && file >= 1) b_cap_t   |= b >> dl;

		PAWN_CAPTURE_TARGETS[BLACK][s] = b_cap_t;
		PAWN_QUIET_TARGETS[BLACK][s]   = b_quiet_t;
	}
}

static void init_sliding_targets(void) {
	// left shifts
	const int u  = 8;
	const int r  = 1;
	const int ul = 7;
	const int ur = 9;
	// right shifts
	const int d  = 8;
	const int l  = 1;
	const int dr = 7;
	const int dl = 9;

	for (int s = 0; s < NUM_SQUARES; s++) {
		Bitboard ray;
		const Bitboard b = (Bitboard)1u << s;
		const Bitboard one_bit = (Bitboard)1u;

		int rank      = sq_to_rank(s);
		int file      = sq_to_file(s);
		int max_up    = NUM_RANKS - rank;
		int max_down  = rank - 0;
		int max_right = NUM_FILES - file;
		int max_left  = file - 0;

		// UP
		// create ray_mask
		ray = (Bitboard)0u;
		for (int i = 1; i < max_up; i++) {
			ray |= b << (i * u);
		}
		RAY_UP[s].ray_mask = ray;
		RAY_UP[s].dir = POS_RAY;

		// compute move targets
		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (!i) targets = 0u;
			else set_field(&targets, 0, NUM_SQUARES - i, i);

			RAY_UP[s].quiet_targets[i]  = targets;
			RAY_UP[s].capture_target[i] = ray & (one_bit << i);
		}

		// RIGHT
		ray = (Bitboard)0u;
		for (int i = 1; i < max_right; i++) {
			ray |= b << (i * r);
		}
		RAY_RIGHT[s].ray_mask = ray;
		RAY_RIGHT[s].dir = POS_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (!i) targets = 0u;
			else    set_field(&targets, 0, NUM_SQUARES - i, i);

			RAY_RIGHT[s].quiet_targets[i]  = targets;
			RAY_RIGHT[s].capture_target[i] = ray & (one_bit << i);
		}

		// DOWN
		ray = (Bitboard)0u;
		for (int i = 1; i <= max_down; i++) {
			ray |= b >> (i * d);
		}
		RAY_DOWN[s].ray_mask = ray;
		RAY_DOWN[s].dir = NEG_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (i == NUM_SQUARES - 1) targets = 0u;
			else                      set_field(&targets, 0, i + 1, 0);

			RAY_DOWN[s].quiet_targets[i]  = targets;
			RAY_DOWN[s].capture_target[i] = ray & (one_bit << i);
		}

		// LEFT
		ray = (Bitboard)0u;
		for (int i = 1; i <= max_left; i++) {
			ray |= b >> (i * l);
		}
		RAY_LEFT[s].ray_mask = ray;
		RAY_LEFT[s].dir = NEG_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (i == NUM_SQUARES - 1) targets = 0u;
			else                      set_field(&targets, 0, i + 1, 0);

			RAY_LEFT[s].quiet_targets[i]  = targets;
			RAY_LEFT[s].capture_target[i] = ray & (one_bit << i);
		}

		// UP-LEFT
		ray = (Bitboard)0u;
		for (int i = 1; i < max_up && i <= max_left; i++) {
			ray |= b << (i * ul);
		}
		RAY_UP_LEFT[s].ray_mask = ray;
		RAY_UP_LEFT[s].dir = POS_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (!i) targets = 0u;
			else    set_field(&targets, 0, NUM_SQUARES - i, i);

			RAY_UP_LEFT[s].quiet_targets[i]  = targets;
			RAY_UP_LEFT[s].capture_target[i] = ray & (one_bit << i);
		}


		// UP-RIGHT
		ray = (Bitboard)0u;
		for (int i = 1; i < max_up && i < max_right; i++) {
			ray |= b << (i * ur);
		}
		RAY_UP_RIGHT[s].ray_mask = ray;
		RAY_UP_RIGHT[s].dir = POS_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (!i) targets = 0u;
			else    set_field(&targets, 0, NUM_SQUARES - i, i);

			RAY_UP_RIGHT[s].quiet_targets[i] = targets;
			RAY_UP_RIGHT[s].capture_target[i] = ray & (one_bit << i);
		}

		// DOWN-RIGHT
		ray = (Bitboard)0u;
		for (int i = 1; i <= max_down && i < max_right; i++) {
			ray |= b >> (i * dr);
		}
		RAY_DOWN_RIGHT[s].ray_mask = ray;
		RAY_DOWN_RIGHT[s].dir = NEG_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (i == NUM_SQUARES - 1) targets = 0u;
			else                      set_field(&targets, 0, i + 1, 0);

			RAY_DOWN_RIGHT[s].quiet_targets[i]  = targets;
			RAY_DOWN_RIGHT[s].capture_target[i] = ray & (one_bit << i);
		}

		// DOWN-LEFT
		ray = (Bitboard)0u;
		for (int i = 1; i <= max_down && i <= max_left; i++) {
			ray |= b >> (i * dl);
		}
		RAY_DOWN_LEFT[s].ray_mask = ray;
		RAY_DOWN_LEFT[s].dir = NEG_RAY;

		for (int i = 0; i < NUM_SQUARES; i++) {
			Bitboard targets = ray;
			if (i == NUM_SQUARES - 1) targets = 0u;
			else                      set_field(&targets, 0, i + 1, 0);

			RAY_DOWN_LEFT[s].quiet_targets[i]  = targets;
			RAY_DOWN_LEFT[s].capture_target[i] = ray & (one_bit << i);
		}
	}
}

// call once during engine initialization
static void init_targets(void) {
	init_knight_targets();
	init_king_targets();
	init_pawn_targets();
	init_sliding_targets();
}
