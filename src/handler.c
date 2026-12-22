/*======================================================================
 * Engine Handler
 *
 * The handler runs the engine using the calls exposed in "engine.h".
 * The handler makes decisions about search time and implements the uci
 * protocol for engine to ui communication.
 *======================================================================*/
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <threads.h>

#include "engine.h"

#define STARTFEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
#define BUFF_SIZE 1024
#define TOK_SIZE  128

// global atomics monitoring search and timings
struct SEARCH_CONTROL {
    atomic_char   IS_SEARCHING;        // is a search active
    atomic_ullong START_TIME;          // nseconds since search started
} SC;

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
    if (t->next) free_tokens(t->next);
    free(t); 
}

// handle uci "position" command
static void uci_position(const Tok_Node* head) {
    if (!head)                         return;
    if (strcmp(head->tok, "position")) return;
    if (!head->next)                   return;

    // try loading starting position
    if (!strcmp(head->next->tok, "startpos")) {
        if (load_position(STARTFEN)) 
            return;
    // try loading custom fen
    } else if (!strcmp(head->next->tok, "fen")) {
        if (!head->next->next || load_position(head->next->next->tok))
            return;
    } else {
        return;
    }

    // check for "moves" command
    if (!head->next->next->next)                      return;
    if (strcmp(head->next->next->next->tok, "moves")) return;

    // try to apply moves to loaded position 
    Tok_Node* curr = head->next->next->next->next;
    while (curr) {
        if (strlen(curr->tok) > 5)    return;
        if (man_make_move(curr->tok)) return;
        curr = curr->next;
    }
}

// print all search information
static void info_dump(void) {
	Search_Info si = query_info();

    // find seconds since search start
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    double diff = (double)ts.tv_sec * 1000000000 + (double)ts.tv_nsec;
    diff -= SC.START_TIME;
    diff /= 1000000000;

    printf("info ");
    printf("depth %i ", si.depth);
    printf("score cp %i ", si.score);
    printf("nodes %llu ", si.nodes);
    printf("nps %llu ", (unsigned long long)(si.nodes / diff));

    printf("pv ");
    for (int i = 0; i < si.pvc; i++) {
        printf("%s ", si.pv[i]);
    }
    printf("\n");
}

// search for an amount of time in ms
// set ms to -1 for infinite search
// should be called in seperate thread
static void search(int ms) {
    // set IS_SEARCHING and return if already searching
    if (atomic_fetch_or(&SC.IS_SEARCHING, (char)1u)) return;
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    SC.START_TIME = ts.tv_sec * 1000000000 + ts.tv_nsec;

    search_async();

    struct timespec sleep = {0, 1};
    int c = 0;
    while (SC.IS_SEARCHING) {
        if (ms != -1) {
            timespec_get(&ts, TIME_UTC);
            unsigned long long diff = ts.tv_sec * 1000000000 + ts.tv_nsec;
            if ((diff - SC.START_TIME) / 1000000 >= ms) {
                SC.IS_SEARCHING = 0;
                break;
            }
        }

        thrd_sleep(&sleep, NULL);
        if (c++ >= 75) {
            c = 0;
            info_dump();
        }
    }

    stop_search();
    
    // final info dump
    info_dump();

    // print best move
	Search_Info si = query_info();
    if (si.pvc > 0) printf("bestmove %s\n", si.pv[0]);
    else            printf("bestmove 0000\n");
}

// handle uci "go" command
static void uci_go(const Tok_Node* head) {
    if (!head)                   return;
    if (strcmp(head->tok, "go")) return;

    int search_ms = -1;

    Tok_Node* curr = head->next;
    while (curr) {
        curr = curr->next;
    }

    thrd_t thr;
    if (thrd_create(&thr, (thrd_start_t)search, (void *)search_ms) != thrd_success)
        return;
    thrd_detach(thr);
}

// kills an active search
static void kill_search(void) {
    SC.IS_SEARCHING = 0;
}

// uci loop
static void uci(void) {
    // reset SC
    SC = (struct SEARCH_CONTROL) {0};

    char buff[BUFF_SIZE];
    int quit = 0;
    while (!quit) {
        // get input from stdin, discard on overflow
        if (!gets_s(buff, BUFF_SIZE)) continue;

        Tok_Node* head = tokenize(buff);
        if (!head) continue;

        // run commands
        if (!strcmp(head->tok, "quit")) {
            quit = 1;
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
            draw_position(buff, BUFF_SIZE);
            printf("%s\n", buff);
        }
        else if (!strcmp(head->tok, "go")) {
            uci_go(head);
        }
        else if (!strcmp(head->tok, "stop")) {
            kill_search();
        }

        free_tokens(head);
    }
}

// program entry
int main(int argc, char**argv) {
	init_engine();
    uci();
}
