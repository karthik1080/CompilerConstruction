#ifndef LEXER_H
#define LEXER_H

#define TOK_LEN 100
#define MAX_TOKENS 10000

typedef enum {
    TK_LT,
    TK_LE,
    TK_ASSIGNOP,
    TK_COMMENT,
    TK_AND,
    TK_OR,
    TK_NOT,
    TK_EQ,
    TK_GT,
    TK_GE,
    TK_NE,
    TK_ID,
    TK_NUM,
    TK_RNUM,
    TK_FUNID,
    TK_RUID,
    TK_SQL,
    TK_SQR,
    TK_COMMA,
    TK_SEM,
    TK_COLON,
    TK_DOT,
    TK_OP,
    TK_CL,
    TK_PLUS,
    TK_MINUS,
    TK_MUL,
    TK_DIV,
    TK_TK_CODE
} Token_ID;

typedef struct {
    Token_ID token_id;
    int lineno;
    char lexeme[TOK_LEN];
} Token;

/* Function declaration */
int get_tokens(char *file_name, Token tokens[]);
void init_dfa() ;
#endif