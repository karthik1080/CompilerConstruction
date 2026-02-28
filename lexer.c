#include <stdio.h>
#include <string.h>

#define TOK_LEN 100
#define MAX_LIM 1000000
#define MAX_LINE 1000
#define MAX_TOKENS 10000

typedef struct {
	int token_id;
	char lexeme[TOK_LEN];
} Token;

typedef struct {
	int accept;
} DFA_state;

/* 
 * Advances DFS by one step
 * Returns -2 if invalid character
 * Returns -1 if not immediately accepted
 * Returns x (x >= 0) if token accepted where x is the number of retractions
 */
int advance_dfa(char c, int dfa, char *curr_lexeme, int lexeme_length) {
	curr_lexeme[lexeme_length] = c;
	lexeme_length++;
	return 0;
}

/*
 * Creates new token from current dfa state
 */
void create_token(Token *token, int dfa, char *curr_lexeme, int lexeme_length) {
	token->token_id = dfa;
	curr_lexeme[lexeme_length] = '\0';
	strcpy(token->lexeme, curr_lexeme);
	curr_lexeme[0] = '\0';
}

int main(int argc, char *argv[]) {
	if (argc != 2) {
		printf("Invalid arguments\n");
		printf("Instructions: \n");
		printf("./lexer source.program\n");
		return 0;
	}

	char *file_name = argv[1];
	char file_buf[MAX_LIM];
	printf("Source file name: %s\n", file_name);
	printf("Starting lexical analysis\n");

	// Read the source file
	FILE *fptr = fopen(file_name, "r");
	if (fptr == NULL) {
		printf("File not found\n");
		return 0;
	}

	// Start tokenization
	int lineno = 1, in_comment = 0, token_no = 0;
	Token tokens[MAX_TOKENS];
	char curr_lexeme[TOK_LEN];
	int dfa = 0, lexeme_length = 0;
	char c;
	while ((c = getc(fptr)) != EOF) {
		switch(c) {
		case '\n':
			if (dfa != 0) {
				printf("Error on line %d during tokenization\n", lineno);
				return 0;
			}
			in_comment = 0;
			lineno++;
			break;
		case ' ':
		case '\t':
		case '\r':
		case '\v':
		case '\f':
			break;
		case '%':
			if (dfa != 0) {
				printf("Error on line %d during tokenization\n", lineno);
				return 0;
			}
			in_comment = 1;
		default:
			if (in_comment) {
				continue;
			}

			// pass to DFA, increment token_no if new token, exit if rejected
			int status = advance_dfa(c, dfa, curr_lexeme, lexeme_length);
			lexeme_length++;
			if (status == -2) {
				printf("Error on line %d during tokenization\n", lineno);
				return 0;
			}
			if (status < 0) {
				continue;
			}

			fseek(fptr, -status, SEEK_CUR);
			create_token(&tokens[token_no], dfa, curr_lexeme, lexeme_length);
			dfa = 0;
			lexeme_length = 0;
			token_no++;
		}
	}
	if (dfa != 0) {
		printf("Error on line %d during tokenization\n", lineno);
		return 0;
	}

	printf("Lexical analysis complete\n");
	fclose(fptr);
}
