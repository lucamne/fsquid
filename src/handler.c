/*======================================================================
 * Engine Handler
 *
 * The handler runs the engine using the calls exposed in "engine.h".
 * The handler makes decisions about search time and implements the uci
 * protocol for engine to ui communication.
 *======================================================================*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine.h"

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
    while (1) {
        char c = cmdstr[i];
        // end of command string
        if (c == '\0') {
            if (in_ws_tok) {
                memcpy((*next)->tok, cmdstr + start, i - start);
                (*next)->tok[i - start] = '\0';
            }
            break;
        }
        // end of whitespace deliminated token
        else if (in_ws_tok) {
            if (is_ws(c)) {
                in_ws_tok = 0;
                memcpy((*next)->tok, cmdstr + start, i - start);
                (*next)->tok[i - start] = '\0';
                next = &(*next)->next;
            }
        }
        // end of <> deliminated token
        else if (in_br_tok) { 
            if (c == '>') {
                in_br_tok = 0;
                memcpy((*next)->tok, cmdstr + start, i - start);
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

// uci loop
static void uci(void) {
    char buff[BUFF_SIZE];
    while (1) {
        // get input from stdin, discard on overflow
        if (!gets_s(buff, BUFF_SIZE)) continue;

        Tok_Node* head = tokenize(buff);
        if (!head) continue;

        // run commands

        if (!strcmp(head->tok, "quit")) {
            free_tokens(head);
            return;
        }

        if (!strcmp(head->tok, "isready")) {
            printf("readyok\n");
        }
        else if (!strcmp(head->tok, "isready")) {
            printf("readyok\n");
        }


        free_tokens(head);
    }
}

// program entry
int main(int argc, char**argv) {
	init_engine();
    uci();
}
