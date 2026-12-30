/*======================================================================
 * Position
 *
 * load position and provide accessors/modifiers
 *======================================================================*/
// castle rights masks
static const unsigned char POS_WK_CASTLE = 0x1u; 
static const unsigned char POS_WQ_CASTLE = 0x2u; 
static const unsigned char POS_BK_CASTLE = 0x4u;
static const unsigned char POS_BQ_CASTLE = 0x8u;
static const int EMPTY_SQUARE = -1;
static const U64 RANK_MASK    = 0xff;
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

#ifndef NDEBUG
// general validation for non-release modes
#define VALIDATE(x) validate_position((x));
static int validate_position(const Position* p) {
	ASSERT(p);
	const Bitboard* pb = p->piece_boards;
	ASSERT(pb[WK]);
	ASSERT(pb[BK]);
	ASSERT((pb[WP] | pb[WN] | pb[WB] | pb[WR] | pb[WQ] | pb[WK]) == p->color_boards[0]);
	ASSERT((pb[BP] | pb[BN] | pb[BB] | pb[BR] | pb[BQ] | pb[BK]) == p->color_boards[1]);
	ASSERT((p->color_boards[0] | p->color_boards[1]) == p->occupied_board);
	ASSERT(p->ep_act == !!p->ep_act);
	ASSERT(is_valid_square(p->ep_sqr));
	ASSERT(p->castle_rights >= 0u && p->castle_rights <= 0xfu);
	return 0;
}
#else
#define VALIDATE(x) ;
#endif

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

static void set_wk_castle(Position* p) {
	ASSERT(p);
	p->castle_rights |= POS_WK_CASTLE;
}

static void set_wq_castle(Position* p) {
	ASSERT(p);
	p->castle_rights |= POS_WQ_CASTLE;
}

static void set_bk_castle(Position* p) {
	ASSERT(p);
	p->castle_rights |= POS_BK_CASTLE;
}

static void set_bq_castle(Position* p) {
	ASSERT(p);
	p->castle_rights |= POS_BQ_CASTLE;
}

static int get_wk_castle(Position* p) {
	ASSERT(p);
	return !!(p->castle_rights & POS_WK_CASTLE);
}

static int get_wq_castle(Position* p) {
	ASSERT(p);
	return !!(p->castle_rights & POS_WQ_CASTLE);
}

static int get_bk_castle(Position* p) {
	ASSERT(p);
	return !!(p->castle_rights & POS_BK_CASTLE);
}

static int get_bq_castle(Position* p) {
	ASSERT(p);
	return !!(p->castle_rights & POS_BQ_CASTLE);
}


// get kingside castle bit of current side to move
static U64 get_kingside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * p->side_to_move;
	return p->castle_rights & (POS_WK_CASTLE << castle_bit_offset);
}

// get queenside castle bit of current side to move
static U64 get_queenside_castle(const Position* p) {
	ASSERT(p);
	int castle_bit_offset = NUM_COLORS * p->side_to_move;
	return p->castle_rights & (POS_WQ_CASTLE << castle_bit_offset);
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
	ASSERT(is_valid_square(pos->ep_sqr));
	ASSERT(pos->castle_rights >= 0 && pos->castle_rights <= 0xfu);

	unsigned char ep_status = pos->ep_act | pos->ep_sqr << 1;
	pos->hash ^= ZOBRIST_SIDE * pos->side_to_move;
	pos->hash ^= ZOBRIST_CASTLE[pos->castle_rights];
	pos->hash ^= ZOBRIST_EP[ep_status];
}

static int sq_to_rank(int square) { 
	ASSERT(is_valid_square(square));
	return SQUARE_TO_RANK[square];
}

static int sq_to_file(int square) { 
	ASSERT(is_valid_square(square));
	return SQUARE_TO_FILE[square];
}

// load a position from given fenstring
// position will be unchanged if fen is ill-formatted
// out: 0=success, 1=failure
static int load_position(Position* position, const char* fen) {
    ASSERT(position);
	ASSERT(fen);

	Position pos   = {0};
	int string_pos = -1;
	int rank       = 7;
	int file       = 0;

	// loop through fen
	while (1) {
		char c = fen[++string_pos];

		// rank complete
		if (file >= 8) {
			if (rank > 0 && c != '/') return 1;
			if (rank == 0)            break;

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
		ASSERT(sq >= 0 && sq <= 63);
		ASSERT(pt >= WP && pt <= BK);

		update_psq_add(&pos, pt, sq);
		set_bit(pos.piece_boards + pt, sq);
		hash_piece(&pos, pt, sq);
		file++;
	}

	// set side to move
	char c = fen[++string_pos];
	switch (c) {
		case 'w': pos.side_to_move = WHITE; break;
		case 'b': pos.side_to_move = BLACK; break;
		default : return 1;
	}

	// set castle rights, expect to be zeroed initially
	string_pos++;
	c = fen[++string_pos];
	while (c != ' ') {
		switch (c) {
			case 'K': set_wk_castle(&pos); break;
			case 'Q': set_wq_castle(&pos); break;
			case 'k': set_bk_castle(&pos); break;
			case 'q': set_bq_castle(&pos); break;
			case '-': break;
			default : return 1;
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

		pos.ep_act = 1;
		pos.ep_sqr = (unsigned char)rf_to_sq(rank, file);
	} else if (c == '-') {
		pos.ep_act = 0;
	} else {
		return 1;
	}

	// get halfmove clock
	string_pos += 2;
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
	pos.halfmoves = (unsigned char)halfmove_sum;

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
	pos.fullmoves = fullmove_sum;

	// init color_boards
	Bitboard white_pieces = 0u;
	Bitboard black_pieces = 0u;
	Piece_Type pt;
	for (pt = WP; pt < BP; pt++) {
		white_pieces |= pos.piece_boards[pt];
	}
	for (pt = BP; pt <= BK; pt++) {
		black_pieces |= pos.piece_boards[pt];
	}

	// init extra bitboards
	pos.color_boards[WHITE] = white_pieces;
	pos.color_boards[BLACK] = black_pieces;
	pos.occupied_board      = white_pieces | black_pieces;
	hash_state(&pos);

    // copy to input position
    *position = pos;

	VALIDATE(position);
	return 0;
}

// populate a buffer with an ascii drawing of the loaded position
// the resulting string will be null terminated
// return number of characters written not including the null terminating byte
// if the buffer is too small, the position drawing will be incomplete
static int draw_position_in_buffer(Position* p, char* buffer, int size) {
    if (!buffer || size <= 0) return 0;
    int total = 0;
    int cout;

	cout = snprintf(buffer, size, "\n    =================================\n");
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	for (int rank = 7; rank >= 0; rank--) {
	    cout = snprintf(buffer, size, "  %i |", rank + 1);
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;

		for (int file = 0; file < 8; file++) {
			int square = rf_to_sq(rank, file);	
			Piece_Type pt = get_piece_at_square(p, square);

			char c;
			switch (pt) {
				case WP: c = 'P'; break;
				case WN: c = 'N'; break;
				case WB: c = 'B'; break;
				case WR: c = 'R'; break;
				case WQ: c = 'Q'; break;
				case WK: c = 'K'; break;
				case BP: c = 'p'; break;
				case BN: c = 'n'; break;
				case BB: c = 'b'; break;
				case BR: c = 'r'; break;
				case BQ: c = 'q'; break;
				case BK: c = 'k'; break;
				default: c = ' '; break;
			}

            cout = snprintf(buffer, size, " %c |", c);
            if (!cout) return total;
            size   -= cout;
            total  += cout;
            buffer += cout;
		}

        cout = snprintf(buffer, size, "\n    =================================\n");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
	}

    cout = snprintf(buffer, size, "      a   b   c   d   e   f   g   h\n");
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	/* print aux information */
	// side to move
	if (p->side_to_move) 
        cout = snprintf(buffer, size, "\n    side to move: black");
	else
        cout = snprintf(buffer, size, "\n    side to move: white");
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	// castle rights
    cout = snprintf(buffer, size, "\n    castle rights: ");
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	if (get_wk_castle(p)) {
        cout = snprintf(buffer, size, "K");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
    }
	if (get_wq_castle(p)) {
        cout = snprintf(buffer, size, "Q");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
    }
	if (get_bk_castle(p)) {
        cout = snprintf(buffer, size, "k");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
    }
	if (get_bq_castle(p)) {
        cout = snprintf(buffer, size, "q");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
    }

    // en passant
    cout = snprintf(buffer, size, "\n    en passant: ");
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	if (!p->ep_act) {
        cout = snprintf(buffer, size, "-");
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
	} else {
		int square = p->ep_sqr;
		int file = sq_to_file(square);
		int rank = sq_to_rank(square);
		char f = 'a' + (char)file;
		char r = '1' + (char)rank;

        cout = snprintf(buffer, size, "%c%c", f, r);
        if (!cout) return total;
        size   -= cout;
        total  += cout;
        buffer += cout;
	}

	// halfmoves
	int halfmoves = p->halfmoves;
    cout = snprintf(buffer, size, "\n    halfmoves: %i", halfmoves);
    if (!cout) return total;
    size   -= cout;
    total  += cout;
    buffer += cout;

	// fullmoves
    cout = snprintf(buffer, size, "\n    fullmoves: %i\n\n", p->fullmoves);
    total  += cout;

    return total;
}
