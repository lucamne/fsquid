/*======================================================================
 * Position
 *
 * load position and provide accessors/modifiers
 *======================================================================*/
// Position state field constants
#define POS_EP_ACTIVE_SHIFT 0
#define POS_EP_STATUS_SHIFT 0	// combines ep active and ep square
#define POS_EP_SQUARE_SHIFT 1
#define POS_ALL_CASTLE_SHIFT 7	// combines all castle rights
#define POS_WK_CASTLE_SHIFT 7
#define POS_WQ_CASTLE_SHIFT 8
#define POS_BK_CASTLE_SHIFT 9
#define POS_BQ_CASTLE_SHIFT 10
#define POS_HALFMOVES_SHIFT 11
static const U64 POS_EP_ACTIVE = 0x1u << POS_EP_ACTIVE_SHIFT;
static const U64 POS_EP_SQUARE = 0x3fu << POS_EP_SQUARE_SHIFT;
static const U64 POS_EP_STATUS = 0x7fu << POS_EP_STATUS_SHIFT;
static const U64 POS_WK_CASTLE = 0x1u << POS_WK_CASTLE_SHIFT;
static const U64 POS_WQ_CASTLE = 0x1u << POS_WQ_CASTLE_SHIFT;
static const U64 POS_BK_CASTLE = 0x1u << POS_BK_CASTLE_SHIFT;
static const U64 POS_BQ_CASTLE = 0x1u << POS_BQ_CASTLE_SHIFT;
static const U64 POS_ALL_CASTLE = 0xfu << POS_ALL_CASTLE_SHIFT;
static const U64 POS_HALFMOVES = 0xffu << POS_HALFMOVES_SHIFT;

static const int EMPTY_SQUARE = -1;
static const U64 RANK_MASK = 0xff;
static const int SQUARE_TO_RANK[NUM_SQUARES] = {
	0, 0, 0, 0, 0, 0, 0, 0,
	1, 1, 1, 1, 1, 1, 1, 1,
	2, 2, 2, 2, 2, 2, 2, 2,
	3, 3, 3, 3, 3, 3, 3, 3,
	4, 4, 4, 4, 4, 4, 4, 4,
	5, 5, 5, 5, 5, 5, 5, 5,
	6, 6, 6, 6, 6, 6, 6, 6,
	7, 7, 7, 7, 7, 7, 7, 7};
static const int SQUARE_TO_FILE[NUM_SQUARES] = {
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7,
	0, 1, 2, 3, 4, 5, 6, 7};

// used in ASSERT checks
static int is_valid_square(int square) { return square >= 0 && square <= 63; }
static int is_valid_pt(Piece_Type pt) { return pt >= WP && pt <= BK; }

// convert rank and file to square
static int rf_to_sq(int rank, int file) { 
	ASSERT(rank >= 0 && rank < NUM_RANKS);
	ASSERT(file >= 0 && rank < NUM_FILES);
	return rank * NUM_FILES + file;
}

static Piece_Type get_piece_at_square(const Position* p, int square) {
	ASSERT(p);
	ASSERT(is_valid_square(square));

	for (Piece_Type pt = WP; pt <= BK; pt++) {
		if (get_bit(p->piece_boards[pt], square))
			return pt;
	}

	return EMPTY_SQUARE;
}

// return a Bitboard masked by rank
static Bitboard get_rank(Bitboard b, int rank) {
	ASSERT(rank >= 0 && rank < NUM_RANKS);
	Bitboard mask = RANK_MASK << (rank * NUM_FILES);
	return b & mask;
}

static void set_piece(Position* p, Piece_Type pt, int square) {
	ASSERT(square >= 0 && square <= 63);
	ASSERT(pt >= WP && pt <= BK);
	set_bit(p->piece_boards + pt, square);
}

/* state field functions */
static U64 get_ep_active(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_ACTIVE) >> POS_EP_ACTIVE_SHIFT;
}

static U64 get_ep_square(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_SQUARE) >> POS_EP_SQUARE_SHIFT;
}

static U64 get_ep_status(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_STATUS) >> POS_EP_STATUS_SHIFT;
}

static U64 get_wk_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_WK_CASTLE) >> POS_WK_CASTLE_SHIFT;
}

static U64 get_wq_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_WQ_CASTLE) >> POS_WQ_CASTLE_SHIFT;
}

static U64 get_bk_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_BK_CASTLE) >> POS_BK_CASTLE_SHIFT;
}

static U64 get_bq_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_BQ_CASTLE) >> POS_BQ_CASTLE_SHIFT;
}

static U64 get_all_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_ALL_CASTLE) >> POS_ALL_CASTLE_SHIFT;
}

static U64 get_halfmoves(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_HALFMOVES) >> POS_HALFMOVES_SHIFT;
}

static void clear_ep_active(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_EP_ACTIVE;
}

static void set_ep_active(Position* p) {
	ASSERT(p);
	p->state_field |= POS_EP_ACTIVE;
}

static void set_ep_square(Position* p, int square) {
	ASSERT(p);
	ASSERT(is_valid_square(square));
	Bitfield b = p->state_field;
	p->state_field = (b & ~POS_EP_SQUARE) | 
		((U64)square << POS_EP_SQUARE_SHIFT);
}

static void clear_wk_castle(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_WK_CASTLE;
}

static void clear_wq_castle(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_WQ_CASTLE;
}

static void clear_bk_castle(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_BK_CASTLE;
}

static void clear_bq_castle(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_BQ_CASTLE;
}

static void set_wk_castle(Position* p) {
	ASSERT(p);
	p->state_field |= POS_WK_CASTLE;
}

static void set_wq_castle(Position* p) {
	ASSERT(p);
	p->state_field |= POS_WQ_CASTLE;
}

static void set_bk_castle(Position* p) {
	ASSERT(p);
	p->state_field |= POS_BK_CASTLE;
}

static void set_bq_castle(Position* p) {
	ASSERT(p);
	p->state_field |= POS_BQ_CASTLE;
}

static void set_halfmoves(Position* p, int halfmoves) {
	ASSERT(p);
	ASSERT(halfmoves <= 0xff);
	Bitfield b = p->state_field;
	p->state_field = (b & ~POS_HALFMOVES) | 
		((U64)halfmoves << POS_HALFMOVES_SHIFT);
}

// get kingside castle bit of current side to move
static U64 get_kingside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * p->side_to_move;
	return p->state_field & (POS_WK_CASTLE << castle_bit_offset);
}

// get queenside castle bit of current side to move
static U64 get_queenside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * p->side_to_move;
	return p->state_field & (POS_WQ_CASTLE << castle_bit_offset);
}

// add or remove piece at square from hash
static void hash_piece(Position* pos, Piece_Type pt, int square) {
	ASSERT(pos);
	ASSERT(is_valid_pt(pt));
	ASSERT(is_valid_square(pt));
	pos->hash ^= ZOBRIST_PIECE_SQUARE[pt][square];
}

// xor keys for current position state with position hash
static void hash_state(Position* pos) {
	ASSERT(pos);
	pos->hash ^= ZOBRIST_SIDE * pos->side_to_move;

	Bitfield ep_status = get_ep_status(pos);
	pos->hash ^= ZOBRIST_EP[ep_status];

	Bitfield castle_rights = get_all_castle(pos);
	pos->hash ^= ZOBRIST_CASTLE[castle_rights];
}

static int sq_to_rank(int square) { 
	ASSERT(is_valid_square(square));
	return SQUARE_TO_RANK[square];
}

static int sq_to_file(int square) { 
	ASSERT(is_valid_square(square));
	return SQUARE_TO_FILE[square];
}


