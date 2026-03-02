#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include "lexer.h"
#include "parser_no.h"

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
 * Main function
 */
int main(int argc, char *argv[]) {
	if (argc != 2 && argc != 3) {
		printf("Invalid arguments\n");
		printf("Instructions: \n");
		printf("./main source.txt\n");
		return 0;
	}
	// Initialize the DFA
	init_dfa();
	// Read source file
	char *file_name = argv[1];
	char file_buf[MAX_CHARS];
	printf("Source file name: %s\n", file_name);
	if (!read_file(file_name, file_buf)) {
		printf("File not found\n");
		return 0;
	}
	int operation = -1;
	if (argc == 3) {
		operation = atoll(argv[2]);
	}
	double parser_cpu_time = -1;
	while (1) {
		if (operation == -1) {
			// Print menu
			printf("0. Exit\n");
			printf("1. Remove comments\n");
			printf("2. Print token list\n");
			printf("3. Verify syntactic correctness\n");
			printf("4. Display time\n");
			printf("Enter operation: ");
			scanf("%d", &operation);
		}
		if (operation == 0) {
			break;
		}
		else if (operation == 1) {
			// Remove comments
			char new_buf[MAX_CHARS];
			remove_comments(file_buf, new_buf);
			printf("Cleaned code:\n%s", new_buf);
		}
		else if (operation == 2) {
			// Print token list
			Token tokens[MAX_TOKENS];
			if (get_tokens(file_buf, tokens)) {
				printf("Lexical analysis successful!\n");
			}
			else {
				printf("Lexical analysis unsuccessful!\n");
			}
		}
		else if (operation == 3) {
			// Step 1: run lexer and write output to file
			const char *lex_out = "lex_output.txt";
			FILE *fp = freopen(lex_out, "w", stdout);
			if (!fp) {
				printf("Error: could not open %s for writing\n", lex_out);
				operation = -1;
				continue;
			}
			Token tokens[MAX_TOKENS];
			get_tokens(file_buf, tokens);

			// Restore stdout
			freopen("/dev/tty", "w", stdout);

			printf("Lexer output written to '%s'\n", lex_out);

			// Step 2: parse from that file
			clock_t start_time = clock();
			main_parser((char *)lex_out);
			clock_t end_time = clock();
			parser_cpu_time = (double)(end_time - start_time);
			printf("\nParsing completed.\n");
		}
		else if (operation == 4) {
			// Display time
			if (parser_cpu_time == -1) {
				printf("Lexer and/or parser have not run\n");
				printf("Select operation 3 first\n");
			}
			else {
				printf("Lexer and parser perform time taken\n");
				printf("Execution CPU time: %f\n", parser_cpu_time);
				printf("Execution time (seconds): %f\n", parser_cpu_time / CLOCKS_PER_SEC);
			}
		}
		else {
			printf("Invalid operation selected\n");
		}
		operation = -1;
	}
}
