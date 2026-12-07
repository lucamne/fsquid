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
#define POS_SIDE_SHIFT 19
#define POS_FULLMOVES_SHIFT 20
static const U32 POS_EP_ACTIVE = 0x1u << POS_EP_ACTIVE_SHIFT;
static const U32 POS_EP_SQUARE = 0x3fu << POS_EP_SQUARE_SHIFT;
static const U32 POS_EP_STATUS = 0x7fu << POS_EP_STATUS_SHIFT;
static const U32 POS_WK_CASTLE = 0x1u << POS_WK_CASTLE_SHIFT;
static const U32 POS_WQ_CASTLE = 0x1u << POS_WQ_CASTLE_SHIFT;
static const U32 POS_BK_CASTLE = 0x1u << POS_BK_CASTLE_SHIFT;
static const U32 POS_BQ_CASTLE = 0x1u << POS_BQ_CASTLE_SHIFT;
static const U32 POS_ALL_CASTLE = 0xfu << POS_ALL_CASTLE_SHIFT;
static const U32 POS_HALFMOVES = 0xffu << POS_HALFMOVES_SHIFT;
static const U32 POS_SIDE_TO_MOVE = 0x1u << POS_SIDE_SHIFT;
static const U32 POS_FULLMOVES = 0x1fffu << POS_FULLMOVES_SHIFT;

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
static U32 get_ep_active(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_ACTIVE) >> POS_EP_ACTIVE_SHIFT;
}

static U32 get_ep_square(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_SQUARE) >> POS_EP_SQUARE_SHIFT;
}

static U32 get_ep_status(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_EP_STATUS) >> POS_EP_STATUS_SHIFT;
}

static U32 get_wk_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_WK_CASTLE) >> POS_WK_CASTLE_SHIFT;
}

static U32 get_wq_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_WQ_CASTLE) >> POS_WQ_CASTLE_SHIFT;
}

static U32 get_bk_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_BK_CASTLE) >> POS_BK_CASTLE_SHIFT;
}

static U32 get_bq_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_BQ_CASTLE) >> POS_BQ_CASTLE_SHIFT;
}

static U32 get_all_castle(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_ALL_CASTLE) >> POS_ALL_CASTLE_SHIFT;
}

static U32 get_halfmoves(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_HALFMOVES) >> POS_HALFMOVES_SHIFT;
}

static U32 get_side_to_move(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_SIDE_TO_MOVE) >> POS_SIDE_SHIFT;
}

static U32 get_fullmoves(const Position* p) {
	ASSERT(p);
	return (p->state_field & POS_FULLMOVES) >> POS_FULLMOVES_SHIFT;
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
	U32 b = p->state_field;
	p->state_field = (b & ~POS_EP_SQUARE) | 
		((U32)square << POS_EP_SQUARE_SHIFT);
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
	U32 b = p->state_field;
	p->state_field = (b & ~POS_HALFMOVES) | 
		((U32)halfmoves << POS_HALFMOVES_SHIFT);
}

static void set_side_to_move(Position* p) {
	ASSERT(p);
	p->state_field |= POS_SIDE_TO_MOVE;
}

static void clear_side_to_move(Position* p) {
	ASSERT(p);
	p->state_field &= ~POS_SIDE_TO_MOVE;
}

static void flip_side_to_move(Position* p) {
	ASSERT(p);
	p->state_field ^= POS_SIDE_TO_MOVE;
}

static void set_fullmoves(Position* p, int fullmoves) {
	ASSERT(p);
	ASSERT(fullmoves <= 0x1fff);
	U32 b = p->state_field;
	p->state_field = (b & ~POS_FULLMOVES) | 
		((U32)fullmoves << POS_FULLMOVES_SHIFT);
}

// get kingside castle bit of current side to move
static U32 get_kingside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * get_side_to_move(p);
	return p->state_field & (POS_WK_CASTLE << castle_bit_offset);
}

// get queenside castle bit of current side to move
static U32 get_queenside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * get_side_to_move(p);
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
	pos->hash ^= ZOBRIST_SIDE * get_side_to_move(pos);

	U32 ep_status = get_ep_status(pos);
	pos->hash ^= ZOBRIST_EP[ep_status];

	U32 castle_rights = get_all_castle(pos);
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

// parse a fenstring into a position
static void update_psq_add(Position* pos, Piece_Type pt, int sq);
static int load_position_from_fen(Position* pos, const char* fen) {
	ASSERT(fen);
	ASSERT(pos);

	*pos = (Position){0};

	int string_pos = -1;
	int rank = 7;
	int file = 0;
	// loop through fen
	while (1) {
		char c = fen[++string_pos];

		// rank complete
		if (file >= 8) {
			if (rank > 0 && c != '/') return 1;
			if (rank == 0) break;

			file = 0;
			rank--;
			c = fen[++string_pos];
		}

		// select piece type
		Piece_Type pt;
		switch (c) {
			case 'r': pt = BR; break;
			case 'n': pt = BN; break;
			case 'b': pt = BB; break;
			case 'q': pt = BQ; break;
			case 'k': pt = BK; break;
			case 'p': pt = BP; break;
			case 'P': pt = WP; break;
			case 'R': pt = WR; break;
			case 'N': pt = WN; break;
			case 'B': pt = WB; break;
			case 'Q': pt = WQ; break;
			case 'K': pt = WK; break;
			default:
				  if (c < '1' || c > '8') return 1;
				  // handle empty squares
				  file += c - '0';
				  continue;
		}
		// update eval, bitboard, hash
		int sq = rf_to_sq(rank, file);
		update_psq_add(pos, pt, sq);
		set_piece(pos, pt, sq);
		hash_piece(pos, pt, sq);
		file++;
	}

	// set side to move
	char c = fen[++string_pos];
	switch (c) {
		case 'w': 
			clear_side_to_move(pos); 
			break;
		case 'b': 
			set_side_to_move(pos); 
			break;
		default:  
			return 1;
	}

	// set castle rights, expect to be zeroed initially
	string_pos++;
	c = fen[++string_pos];
	while (c != ' ') {
		switch (c) {
			case 'K': set_wk_castle(pos); break;
			case 'Q': set_wq_castle(pos); break;
			case 'k': set_bk_castle(pos); break;
			case 'q': set_bq_castle(pos); break;
			case '-': break;
			default: return 1;
		}
		c = fen[++string_pos];
	}

	// set ep square
	c = fen[++string_pos];
	if (c >= 'a' && c <= 'h') {
		file = c - 'a';
		c = fen[++string_pos];
		// error if rank is not 1-8
		if (c < '1' || c > '8') return 1;
		rank = c - '1';
		set_ep_active(pos);
		set_ep_square(pos, rf_to_sq(rank, file));
	} else if (c == '-') {
		clear_ep_active(pos);
	} else {
		return 1;
	}

	// get halfmove clock
	string_pos+=2;
	int num_len = 0;
	c = fen[string_pos];
	if (c < '0' || c > '9') return 1;
	// find length of halfmove ascii number
	while (c >= '0' && c <= '9') c = fen[string_pos + ++num_len];

	int halfmove_sum = 0;
	for (;num_len > 0; num_len--) {
		int mult = 1;
		for(int i = 0; i < num_len - 1; i++) mult *= 10;
		halfmove_sum += mult * (fen[string_pos++] - '0');
	}
	set_halfmoves(pos, halfmove_sum);

	// get fullmove clock
	if (c != ' ') return 1;
	string_pos++;

	num_len = 0;
	c = fen[string_pos];
	if (c < '0' || c > '9') return 1;
	// find length of halfmove ascii number
	while (c >= '0' && c <= '9') c = fen[string_pos + ++num_len];

	int fullmove_sum = 0;
	for (;num_len > 0; num_len--) {
		int mult = 1;
		for(int i = 0; i < num_len - 1; i++) mult *= 10;
		fullmove_sum += mult * (fen[string_pos++] - '0');
	}
	set_fullmoves(pos, fullmove_sum);

	// init color_boards
	Bitboard white_pieces = 0u;
	Bitboard black_pieces = 0u;
	Piece_Type pt;
	for (pt = WP; pt < BP; pt++) {
		white_pieces |= pos->piece_boards[pt];
	}
	for (pt = BP; pt <= BK; pt++) {
		black_pieces |= pos->piece_boards[pt];
	}

	// init extra bitboards
	pos->color_boards[WHITE] = white_pieces;
	pos->color_boards[BLACK] = black_pieces;
	pos->occupied_board = white_pieces | black_pieces;
	hash_state(pos);
	return 0;
}


