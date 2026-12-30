#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <threads.h>

/*======================================================================
 * Internal Types and Constants
 *======================================================================*/
#define ASSERT(x) assert((x))

// prevent inlining in profile build
#ifdef PROFILE
#ifdef WINDOWS
#define NOINLINE __declspec(noinline) 
#else
#define NOINLINE
#endif
#else
#define NOINLINE
#endif

typedef uint64_t U64, Bitboard, Hash;
typedef uint32_t U32;

#define NUM_SQUARES 64
#define NUM_FILES   8
#define NUM_RANKS   8
#define NUM_COLORS  2
#define WHITE       0u
#define BLACK       1u

#define COLOR_OFFSET             6           // int difference between colors
#define NUM_PIECE_TYPES          12
#define NUM_PIECE_TYPES_PER_SIDE 6
typedef enum {
	WP = 0, WN, WB, WR, WQ, WK, 
	BP, BN, BB, BR, BQ, BK} Piece_Type;

typedef struct {
	// bitboard index to square mapping is provided in square_mapping.xlsx

	Bitboard piece_boards[NUM_PIECE_TYPES];  // piece locations
	Bitboard color_boards[NUM_COLORS];       // union of white/black locations
	Bitboard occupied_board;                 // union of all locations

	unsigned char ep_act;                    // is en passant square active
	unsigned char ep_sqr;                    // en passant square
	unsigned char castle_rights;             // who can castle and where 
                                             // (bitfield)
	unsigned char halfmoves; 
	unsigned char side_to_move;

	int fullmoves; 
	Hash hash;                               // unique(ish) position hash
	
	// updated by make_move()
	int psq_mg;                              // middlegame piece square eval 
	int psq_eg;                              // endgame piece square eval
	int gamephase;                           // current game phase
} Position;

typedef U32 Move;                  // internal move encoding
// bits   | data
// ------------------------------
// 0-5    = source square
// 6-11	  = destination square
// 12-15  = source piece type
// 16     = is a capture
// 17-20  = captured piece type
// 21     = is a promotion
// 22-25  = promotion piece type
// 26-29  = castle type
// 30     = need safety check

typedef char AMove[6];             // move in long algebraic notation

// records position history for draws by repetition checking
#define MAX_HALFMOVES 100          // max halfmoves before positions is a draw
typedef struct {
	U64 positions[MAX_HALFMOVES + 1]; // +1 because engine adds moves to history
                                      // before checking halfmove draw limit
	int num_positions;
} History;

/*======================================================================
 * Global Storage
 *
 * Data structures that are accessible to main and search threads.
 * The main thread updates these structures based on user input. Search
 * threads search using these structures.
 *======================================================================*/
struct {
    Position position;                 // current position to search
    History  history;                  // current history to search with
    atomic_uchar lock;                 // used for a spinlock
} GLOBAL_STORAGE;

// engage spinlock
static void lock_global_storage(void) {
    while (atomic_fetch_or(&GLOBAL_STORAGE.lock, 1u));
}

// release spinlock
static void unlock_global_storage(void) {
    GLOBAL_STORAGE.lock = 0;
}

/*======================================================================
 * Direct Includes
 *
 * These source files are include directly without headers due to
 * their tight integration with other areas of the code. They are
 * seperated only for clarity.
 *======================================================================*/
#include "bit.c"                       // bitwise utilities
#include "zobrist.c"                   // zobrist keys for hashing
#include "eval.c"                      // evaluation tools
#include "position.c"                  // position helpers
#include "target.c"                    // precomputed target tables
#include "move.c"                      // move generation and move making
#include "tt.c"                        // transposition table helpers
#include "ftime.c"                     // timing utilities
#include "search.c"                    // search game tree for best move
#include "bench.c"                     // benchmarking tools

/*======================================================================
 * Main
 *======================================================================*/
#define STARTFEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define BUFF_SIZE 1024
#define TOK_SIZE  128

// token linked list node
typedef struct Tok_Node {
    char tok[TOK_SIZE];
    struct Tok_Node* next;
} Tok_Node;


// return 1 if c is a whitespace character, 0 if not
static int is_ws(char c) {
    return c == '\t' || c == '\n' || c == '\v' || 
           c == '\f' || c == '\r' || c == ' ';
}

// tokenize command string into linked list
// commands are either deliminated by whitespace or are enclosed by <>
// whitespace deliminated tokens can be concluded by a null-terminating character
//
// cmdstr MUST be null-terminated
//
// linked list memory will be allocated by this function
// pass linked list head to free_tokens() to free linked list memory
//
// return head of linked list
static Tok_Node* tokenize(char* cmdstr) {
    Tok_Node* head  = NULL;
    Tok_Node** next = &head;

    int in_ws_tok = 0;       // in token deliminated by whitespace
    int in_br_tok = 0;       // in token deliminated by <>
    int start = 0;
    int i = 0;
    int len = 0;
    while (1) {
        char c = cmdstr[i];
        // end of command string
        if (c == '\0' || i >= BUFF_SIZE - 1) {
            if (in_ws_tok) {
                if (i - start < TOK_SIZE) len = i - start;
                else                      len = TOK_SIZE - 1;

                memcpy((*next)->tok, cmdstr + start, len);
                (*next)->tok[i - start] = '\0';
            }
            break;
        }
        // end of whitespace deliminated token
        else if (in_ws_tok) {
            if (is_ws(c)) {
                in_ws_tok = 0;
                if (i - start < TOK_SIZE) len = i - start;
                else                      len = TOK_SIZE - 1;

                memcpy((*next)->tok, cmdstr + start, len);
                (*next)->tok[i - start] = '\0';
                next = &(*next)->next;
            }
        }
        // end of <> deliminated token
        else if (in_br_tok) { 
            if (c == '>') {
                in_br_tok = 0;
                if (i - start < TOK_SIZE) len = i - start;
                else                      len = TOK_SIZE - 1;

                memcpy((*next)->tok, cmdstr + start, len);
                (*next)->tok[i - start] = '\0';
                next = &(*next)->next;
            }
        }
        // start of <> deliminated token
        else if (c == '<' && cmdstr[i + 1] != '\0') {
            *next = calloc(1, sizeof(Tok_Node));
            in_br_tok = 1;
            start = i + 1;
        }
        // start of whitespace deliminated token
        else if (!is_ws(c)) {
            *next = calloc(1, sizeof(Tok_Node));
            in_ws_tok = 1;
            start = i;
        }
        i++;
    }
    return head;
}

// recursively free linked list memory
static void free_tokens(Tok_Node* t) {
    if (!t)       return;
    if (t->next)  free_tokens(t->next);
    free(t); 
}

// handle uci "position" command
// update GLOBAL_STORAGE position and history 
//
// position and history will either be unchanged or updated to a valid state
static void uci_position(const Tok_Node* head) {
    if (!head)                         return;
    if (strcmp(head->tok, "position")) return;
    if (!head->next)                   return;

    lock_global_storage();

    Tok_Node* curr = head->next;
    Position temp_pos = {0};

    // try loading starting position
    if (!strcmp(curr->tok, "startpos")) {
        if (load_position(&temp_pos, STARTFEN)) {
            unlock_global_storage();
            return;
        }
        curr = curr->next;
    // try loading custom fen
    } else if (!strcmp(curr->tok, "fen")) {
        curr = curr->next;
        if (!curr || load_position(&temp_pos, curr->tok)) {
            unlock_global_storage();
            return;
        }
        curr = curr->next;
    } else {
        unlock_global_storage();
        return;
    }

    // update position
    GLOBAL_STORAGE.position = temp_pos;
    GLOBAL_STORAGE.history.num_positions = 0;

    // check for "moves" command
    if (!curr || strcmp(curr->tok, "moves")) {
        unlock_global_storage();
        return;
    }

    // try to apply moves to loaded position 
    curr = curr->next;
    while (curr) {
        if (strlen(curr->tok) > 5) {
            unlock_global_storage();
            return;
        }

        temp_pos = GLOBAL_STORAGE.position;
        if (manual_make_move(&temp_pos, curr->tok)) {
            unlock_global_storage();
            return;
        }

        // if halfmoves is 0 reset history
        // no repetitions can occur before this point
        if (!temp_pos.halfmoves) 
            GLOBAL_STORAGE.history.num_positions = 0;

        // update position and history
        GLOBAL_STORAGE.position = temp_pos;

        // if history is full stop storing moves
        // this should be fine as the position is either a draw or checkmate
        if (GLOBAL_STORAGE.history.num_positions < MAX_HALFMOVES){
            GLOBAL_STORAGE.history.positions[GLOBAL_STORAGE.history.num_positions++] 
                = temp_pos.hash;
        }
        ASSERT(GLOBAL_STORAGE.history.num_positions == temp_pos.halfmoves - 1);

        curr = curr->next;
    }
    unlock_global_storage();
}

// convert null-terminated string to positive int
// converts until first non-number
// return -1 on failure
static int str_to_int(const char* str) {
	int num_len = 0;
	char c = str[num_len];
	if (c < '0' || c > '9') return -1;

	// find length of halfmove ascii number
	while (c >= '0' && c <= '9') c = str[++num_len];

	int sum  = 0;
    int mult = 1;
	for (;num_len > 0; num_len--) {
        sum  += mult * (str[num_len - 1] - '0');
        mult *= 10;
	}

    return sum;
}

static void uci_go(const Tok_Node* head) {
    if (!head) return;

    int wtime = -1;
    int btime = -1;
    int winc  = -1;
    int binc  = -1;

    head = head->next;
    while (head) {
        if (!strcmp(head->tok, "infinite")) {
            break;
        }
        else if (!strcmp(head->tok, "wtime")) {
            head = head->next;
            if (!head) break;
            wtime = str_to_int(head->tok);
        }
        else if (!strcmp(head->tok, "btime")) {
            head = head->next;
            if (!head) break;
            btime = str_to_int(head->tok);
        }
        else if (!strcmp(head->tok, "winc")) {
            head = head->next;
            if (!head) break;
            winc = str_to_int(head->tok);
        }
        else if (!strcmp(head->tok, "binc")) {
            head = head->next;
            if (!head) break;
            binc = str_to_int(head->tok);
        }

        head = head->next;
    }


    // time management strategy
    int search_time = 0;
    int timed = 0;

    lock_global_storage();
    int side_to_move = GLOBAL_STORAGE.position.side_to_move;
    unlock_global_storage();

    if (side_to_move) {
        if (btime >= 0) {
            search_time += btime / 20 + 1;
            timed = 1;
        }
        else if (binc > 0) {
            search_time += binc  / 20 + 1;
            timed = 1;
        }
    } else {
        if (wtime >= 0) {
            search_time += wtime / 20 + 1;
            timed = 1;
        }
        else if (winc > 0) {
            search_time += winc  / 20 + 1;
            timed = 1;
        }
    }

    // optionally set search time
    if (timed) {
        EXTERN_CONTROLS.STOPTIME = get_time_ms() + search_time;
        EXTERN_CONTROLS.TIMED    = 1;
    } else {
        EXTERN_CONTROLS.TIMED    = 0;
    }

    // send go signal to control plane
    // control plane will reset when received
    EXTERN_CONTROLS.GO = 1;

    // wait for control plane to turn off ready signal
    while (EXTERN_CONTROLS.READY);
}

int main(int argc, char** argv) {
    // uci gui may need unbuffered output
    // TODO remove
    setvbuf(stdout, NULL, _IONBF, 1);

    // initialize runtime "constants"
    init_targets();
    init_psq();
    init_zobrist_keys();

    // init global data structures
    if (load_position(&GLOBAL_STORAGE.position, STARTFEN)) return 1;
    GLOBAL_STORAGE.history = (History){0};
    GLOBAL_STORAGE.lock = 0;

    // init external search plane controls
    EXTERN_CONTROLS.GO       = 0;
    EXTERN_CONTROLS.STOP     = 0;
    EXTERN_CONTROLS.READY    = 0;
    EXTERN_CONTROLS.STOPTIME = 0;
    EXTERN_CONTROLS.TIMED    = 0;

    // start search control plane
    thrd_t search_control_thrd;
    int o = thrd_create(&search_control_thrd, 
            (thrd_start_t)search_control_plane, 
            NULL);
    if (o != thrd_success) return 1;

    // input handling loop
    char buff[BUFF_SIZE];
    while (1) {
        // get input from stdin, discard on overflow
        if (!gets_s(buff, BUFF_SIZE)) continue;

        Tok_Node* head = tokenize(buff);
        if (!head) continue;

        // run commands
        if (!strcmp(head->tok, "quit")) {
            break;
        }
        else if (!strcmp(head->tok, "isready")) {
            printf("readyok\n");
        }
        else if (!strcmp(head->tok, "uci")) {
            printf("id name %s\n", VERSION);
            printf("id author %s\n", AUTHOR);
            printf("uciok\n");
        }
        else if (!strcmp(head->tok, "position")) {
            uci_position(head);
        }
        else if (!strcmp(head->tok, "d")) {
            lock_global_storage();
            Position p = GLOBAL_STORAGE.position;
            unlock_global_storage();

            draw_position_in_buffer(&p, buff, BUFF_SIZE);
            printf("%s\n", buff);
        }
        else if (!strcmp(head->tok, "go")) {
            if (EXTERN_CONTROLS.READY) {
                if (EXTERN_CONTROLS.ERROR) break;
                uci_go(head);
            } else {
                printf("info string search already in progress\n");
            }
        }
        else if (!strcmp(head->tok, "stop")) {
            if (!EXTERN_CONTROLS.READY) {
                if (EXTERN_CONTROLS.ERROR) break;

                // send stop signal to control plane
                // signal will be reset by control plane
                EXTERN_CONTROLS.STOP = 1;
            }
        }

        free_tokens(head);
    }
}
