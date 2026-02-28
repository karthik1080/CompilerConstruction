#include <stdio.h>
#include <string.h>

#define MAX_CHARS 1000000
#define TOK_LEN 100
#define MAX_LINE 1000
#define MAX_TOKENS 10000
#define MAX_TOKEN_ASCII 126
#define CHAR_GROUPS 133
#define DFA_STATES 61

typedef struct {
	int token_id;
	char lexeme[TOK_LEN];
} Token;

// DFA related structures
int transition_table[DFA_STATES][CHAR_GROUPS];
int accept[DFA_STATES], token_info[DFA_STATES];

/**
 * Create the DFA
 */
void init_dfa() {

}

/*
 * Read file and put contents in character buffer
 */
int read_file(char *file_name, char *file_buf) {
	FILE *fptr = fopen(file_name, "r");
	if (fptr == NULL) {
		return 0;
	}

	int i = 0;
	char c;
	while ((c = fgetc(fptr)) != EOF) {
		file_buf[i++] = c;
	}
	file_buf[i] = '\0';
	fclose(fptr);
	return 1;
}

/*
 * Convert a character to a character group
 * Some large character groups are clumped together
 * Single character groups are addressed directly via their ASCII value
 * Largest character with a special group has ASCII value 126
 */
int char_to_group(char c) {
	if (c == 'a' || c >= 'e' && c <= 'z') return MAX_TOKEN_ASCII + 1; // [a|e-z]
	if (c >= 'b' && c <= 'd') return MAX_TOKEN_ASCII + 2; // [b-d]
	if (c >= '2' && c <= '7') return MAX_TOKEN_ASCII + 3; // [2-7]
	if (c >= '0' && c <= '1' || c >= '8' && c <= '9') return MAX_TOKEN_ASCII + 4; // [0-1|8-9]
	if (c >= 'A' && c <= 'D' || c >= 'F' && c <= 'Z') return MAX_TOKEN_ASCII + 5; // [A-D|F-Z]
	if (c > MAX_TOKEN_ASCII) return MAX_TOKEN_ASCII + 6; // Other
	return c;
}

/* 
 * Advances DFS by one step
 * Returns -2 if invalid character
 * Returns -1 if not immediately accepted
 * Returns x (x >= 0) if token accepted where x is the number of retractions
 */
int advance_dfa(char c, int *dfa, char *curr_lexeme, int lexeme_length) {
	curr_lexeme[lexeme_length] = c;
	lexeme_length++;

	*dfa = transition_table[*dfa][char_to_group(c)];
	if (*dfa == -1) {
		return -2;
	}
	return accept[*dfa];
}

/*
 * Creates new token from current dfa state
 */
void create_token(Token *token, int dfa, char *curr_lexeme, int lexeme_length) {
	token->token_id = token_info[dfa];
	curr_lexeme[lexeme_length] = '\0';
	strcpy(token->lexeme, curr_lexeme);
	printf("Token: %d -> '%s'\n", token->token_id, token->lexeme);
	curr_lexeme[0] = '\0';
}

/*
 * Remove comments from source code in file_buf and put 
 * cleaned code in new_file
 */
void remove_comments(char *file_buf, char *new_file) {
	int length = strlen(file_buf), in_comment = 0, empty_line = 1, j = 0;
	for (int i = 0; i < length; i++) {
		switch(file_buf[i]) {
		case '%':
			in_comment = 1;
			break;
		case '\r':
		case '\n':
			in_comment = 0;
			if (empty_line) {
				break;
			}
			empty_line = 1;
		default:
			if (!in_comment) {
				empty_line = 0;
				new_file[j++] = file_buf[i];
			}
		}
	}
	new_file[j] = '\0';
}

int main(int argc, char *argv[]) {
	if (argc != 2) {
		printf("Invalid arguments\n");
		printf("Instructions: \n");
		printf("./lexer source.program\n");
		return 0;
	}

	// Read source file
	char *file_name = argv[1];
	char file_buf[MAX_CHARS];
	printf("Source file name: %s\n", file_name);
	if (!read_file(file_name, file_buf)) {
		printf("File not found\n");
		return 0;
	}

	// Start tokenization
	printf("Starting lexical analysis\n");
	int lineno = 1, in_comment = 0, token_no = 0, length = strlen(file_buf);
	Token tokens[MAX_TOKENS];
	char curr_lexeme[TOK_LEN];
	int dfa = 0, lexeme_length = 0, i = 0;
	for (int i = 0; i < length; i++) {
		switch(file_buf[i]) {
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
			int status = advance_dfa(file_buf[i], &dfa, curr_lexeme, lexeme_length);
			lexeme_length++;
			if (status == -2) {
				printf("Error on line %d during tokenization\n", lineno);
				return 0;
			}
			if (status < 0) {
				continue;
			}

			i -= status;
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
}
