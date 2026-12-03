/*======================================================================
 * Zobrist Keys
 *
 * setup zobrist keys for position hashing
 *======================================================================*/
// zobrist keys
#define NUM_CASTLE_PERMS 16
#define NUM_EP_PERMS 128	//6bits for square, 1 bit for active
static U64 ZOBRIST_PIECE_SQUARE[NUM_PIECE_TYPES][NUM_SQUARES];
static U64 ZOBRIST_SIDE;
static U64 ZOBRIST_CASTLE[NUM_CASTLE_PERMS];
static U64 ZOBRIST_EP[NUM_EP_PERMS];

// data used by prng
typedef struct Ranctx { U64 a; U64 b; U64 c; U64 d; } Ranctx;

// return a pseudo random number
#define rot(x,k) (((x)<<(k))|((x)>>(64-(k))))
static U64 get_rand(Ranctx* x) {
    U64 e = x->a - rot(x->b, 7);
    x->a = x->b ^ rot(x->c, 13);
    x->b = x->c + rot(x->d, 37);
    x->c = x->d + e;
    x->d = e + x->a;
    return x->d;
}

// init the pseudo random number generator
static void init_prng(Ranctx *x, U64 seed) {
    U64 i;
    x->a = 0xf1ea5eed, x->b = x->c = x->d = seed;
    for (i=0; i<20; ++i) {
        get_rand(x);
    }
}

// init zobrist keys for hashing
// call during engine initialization
static void init_zobrist_keys(void) {
	Ranctx ranctx;
	const U64 PRNG_SEED = 0xd6356ab04df90041;
	init_prng(&ranctx, PRNG_SEED);
	// piece square keys
	for (Piece_Type pt = WP; pt <= BK; pt++) {
		for (int s = 0; s < NUM_SQUARES; s++) {
			ZOBRIST_PIECE_SQUARE[pt][s] = get_rand(&ranctx);
		}
	}

	// side to move
	ZOBRIST_SIDE = get_rand(&ranctx);

	// castling
	for (int i = 0; i < NUM_CASTLE_PERMS; i++) {
		ZOBRIST_CASTLE[i] = get_rand(&ranctx);
	}

	// ep square
	// all inactive squares get same key
	U64 no_ep = get_rand(&ranctx);
	for (int i = 0; i <= 0x3f; i++) {
		ZOBRIST_EP[i] = no_ep;
	}
	// active squares get their own key
	for (int i = 0x40; i < NUM_EP_PERMS; i++) {
		ZOBRIST_EP[i] = get_rand(&ranctx);
	}
}
