/*======================================================================
 * Main
 *
 * Main engine loop. Implements a command line interface that follows
 * the Universal Chess Interface (UCI) protocol.
 *
 * Directly included at the bottom of "engine.c"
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
    int start     = 0;
    int i         = 0;
    int len       = 0;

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

        // update history with last move
        // if halfmoves is 0 reset history
        // no repetitions can occur before this point
        if (!temp_pos.halfmoves) {
            GLOBAL_STORAGE.history.num_positions = 0;
        } 
        // if history is full stop storing moves
        // this should be fine as the position is either a draw or checkmate
        else if (GLOBAL_STORAGE.history.num_positions < MAX_HALFMOVES){
            GLOBAL_STORAGE.history.positions[GLOBAL_STORAGE.history.num_positions++] 
                = GLOBAL_STORAGE.position.hash;

            ASSERT(GLOBAL_STORAGE.history.num_positions == temp_pos.halfmoves);
        }

        // update position
        GLOBAL_STORAGE.position = temp_pos;

        curr = curr->next;
    }
    unlock_global_storage();
}

// process uci "go" command and execute a search
// handles time management strategy
static void uci_go(const Tok_Node* head) {
    if (!head) return;

    int wtime = -1;
    int btime = -1;
    int winc  = -1;
    int binc  = -1;

    // parse out "go" command arguments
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

    // release brake on control plane
    EXTERN_CONTROLS.READY = 0;
    EXTERN_CONTROLS.BRAKE = 0;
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
    EXTERN_CONTROLS.BRAKE    = 1;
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
                if (EXTERN_CONTROLS.ERROR) {
                    printf("info string fatal error on search thread.");
                    printf("Terminating program...\n");
                    break;
                }
                uci_go(head);
            } else {
                printf("info string search already in progress\n");
            }
        }

        else if (!strcmp(head->tok, "stop")) {
            if (!EXTERN_CONTROLS.READY) {
                if (EXTERN_CONTROLS.ERROR) {
                    printf("info string fatal error on search thread.");
                    printf("Terminating program...\n");
                    break;
                }

                // send stop signal to control plane
                EXTERN_CONTROLS.BRAKE = 1;

                // wait for engine to stop
                while (!EXTERN_CONTROLS.READY);
            } else {
                printf("info string no search in progress\n");
            }
        }

        // free command linked list
        free_tokens(head);
    }
}
