#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser_no.h"
#include "lexer.h"

#define MAX_PRODUCTIONS  250
#define MAX_SYMBOLS      100
#define MAX_LEN          100
#define MAX_TREE_NODES   20000
#define STACK_SIZE       2000
#define TOK_LEN          100
#define MAX_TOKENS       2000

// struct with token name, line number and lexeme

typedef struct {
    char token_name[MAX_LEN]; 
    int  lineno;
    char lexeme[TOK_LEN];
} ParserToken;

typedef struct ParseTreeNode {
    char symbol[MAX_LEN];
    int  isLeaf;
    Token tokenInfo;
    struct ParseTreeNode *firstChild;
    struct ParseTreeNode *nextSibling;
    struct ParseTreeNode *parent;
} *parseTree;


// grammar stuff
typedef struct {
    char rules[MAX_PRODUCTIONS][MAX_SYMBOLS][MAX_LEN];
    int  num_productions;
} grammar;

typedef struct {
    int  FIRST[MAX_SYMBOLS][MAX_SYMBOLS];
    int  FOLLOW[MAX_SYMBOLS][MAX_SYMBOLS];
    char nonTerminals[MAX_SYMBOLS][MAX_LEN];
    int  num_nonTerminals;
    char terminals[MAX_SYMBOLS][MAX_LEN];
    int  num_terminals;
    int  epsIdx;
    int  dollarIdx;
} FirstAndFollow;

typedef int table[MAX_SYMBOLS][MAX_SYMBOLS];




// global vars
grammar        G;
FirstAndFollow FF;
table          T;

static struct ParseTreeNode tree_nodes[MAX_TREE_NODES];
static int tree_nodeIdx = 0;

Token rawTokenStream[MAX_TOKENS];
Token cleanTokenStream[MAX_TOKENS];


 
  // Reads lines: "Token at line X: TK_NAME -> 'lexeme'
 
int load_tokens_from_file(const char *filename, ParserToken tokens[]) {
    FILE *fp = fopen(filename, "r");
    if (!fp) { 
        printf("Error: Could not open %s\n", filename); 
        return 0; 
    }
    char line[512];
    int  count = 0;
    while (fgets(line, sizeof(line), fp)) {
        int  lineno;
        char tok_name[MAX_LEN], lexeme[TOK_LEN];
        if (sscanf(line, "Token at line %d: %s -> '%[^']'", &lineno, tok_name, lexeme) == 3){
            tokens[count].lineno = lineno;
            strcpy(tokens[count].token_name, tok_name);
            strcpy(tokens[count].lexeme,     lexeme);
            count++;
            if (count >= MAX_TOKENS) {
                printf("Warning: Max tokens reached.\n");
                break;
            }
        }
    }
    fclose(fp);
    
    strcpy(tokens[count].token_name, "$");
    strcpy(tokens[count].lexeme,"$");
    tokens[count].lineno = -1;
    return 1;
}


  // Parse tree helper material
 
parseTree createNode(const char *symb, int isLeaf, parseTree parent) {
    if (tree_nodeIdx >= MAX_TREE_NODES) return NULL;

    parseTree n = &tree_nodes[tree_nodeIdx++];

    strcpy(n->symbol, symb);
    n->isLeaf = isLeaf;
    n->parent = parent;
    n->firstChild = NULL;
    n->nextSibling = NULL;

    /* Initialize lexer token info */
    n->tokenInfo.token_id = -1;
    n->tokenInfo.lineno = -1;
    n->tokenInfo.lexeme[0] = '\0';

    return n;
}

void addChild(parseTree parent, parseTree child) {
    if (!parent->firstChild) {
        parent->firstChild = child; 
        return; 
    }
    parseTree t = parent->firstChild;
    while (t->nextSibling){
            t = t->nextSibling;
    }
    t->nextSibling = child;
}


 // Grammar helpers
 
int isNonTerm(const char *s) {
    return s[0] == '<'; 
}

int getIdx(char arr[][MAX_LEN], int count, const char *s) {
    for (int i = 0; i < count; i++){
        if (strcmp(arr[i], s) == 0){
            return i;
        }
    }
    
    return -1;
}

void readGrammar(const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        printf("Error: Could not open grammar %s\n", filename); 
        exit(1); 
    }
    char line[512];
    G.num_productions = 0;
    while (fgets(line, sizeof(line), fp)) {
        char *arrow = strstr(line, "===>");
        if (!arrow) continue;
        *arrow = '\0';
        char lhs[MAX_LEN];
        sscanf(line, "%s", lhs);
        char *rhsPart = arrow + 4;
        char *tok = strtok(rhsPart, " \t\n\r");
        int symbIdx = 0;
        strcpy(G.rules[G.num_productions][symbIdx++], lhs);
        while (tok) {
            if (strcmp(tok, "|") == 0) {
                G.num_productions++;
                symbIdx = 0;
                strcpy(G.rules[G.num_productions][symbIdx++], lhs);
            } 
            else {
                strcpy(G.rules[G.num_productions][symbIdx++], tok);
            }
            tok = strtok(NULL, " \t\n\r");
        }
        G.num_productions++;
    }
    fclose(fp);
}

 
  //computing the first and follow sets  
FirstAndFollow ComputeFirstFollow(grammar g) {
    FirstAndFollow f;
    memset(&f, 0, sizeof(f));
    f.epsIdx = -1; 
    f.dollarIdx = -1;

    for (int i = 0; i < g.num_productions; i++) {
        if (getIdx(f.nonTerminals, f.num_nonTerminals, g.rules[i][0]) == -1){
            strcpy(f.nonTerminals[f.num_nonTerminals++], g.rules[i][0]);
        }
            
        for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
            char *s = g.rules[i][j];
            if (isNonTerm(s)) {
                if (getIdx(f.nonTerminals, f.num_nonTerminals, s) == -1){
                    strcpy(f.nonTerminals[f.num_nonTerminals++], s);
                }
                    
            } 
            else if (strcmp(s, "eps") != 0 && getIdx(f.terminals, f.num_terminals, s) == -1) {
                strcpy(f.terminals[f.num_terminals++], s);
            }
        }
    }
    strcpy(f.terminals[f.num_terminals], "eps"); 
    f.epsIdx = f.num_terminals++;
    strcpy(f.terminals[f.num_terminals], "$");   
    f.dollarIdx = f.num_terminals++;

    int changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < g.num_productions; i++) {
            int lhs = getIdx(f.nonTerminals, f.num_nonTerminals, g.rules[i][0]);
            int nullable_flag = 1;
            for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
                char *s = g.rules[i][j];
                if (strcmp(s, "eps") == 0){
                    break;
                } 
                if (!isNonTerm(s)) {
                    int tokid = getIdx(f.terminals, f.num_terminals, s);
                    if (!f.FIRST[lhs][tokid]) {
                        f.FIRST[lhs][tokid] = 1; 
                        changed = 1; 
                    }
                    nullable_flag = 0; 
                    break;
                }
                int rhs = getIdx(f.nonTerminals, f.num_nonTerminals, s);
                for (int k = 0; k < f.num_terminals; k++){
                    if (k != f.epsIdx && f.FIRST[rhs][k] && !f.FIRST[lhs][k]) { 
                        f.FIRST[lhs][k] = 1; 
                        changed = 1; 
                    }
                }
                    
                if (!f.FIRST[rhs][f.epsIdx]) { 
                    nullable_flag = 0; 
                    break; 
                }
            }
            if (nullable_flag && !f.FIRST[lhs][f.epsIdx]) { 
                f.FIRST[lhs][f.epsIdx] = 1; 
                changed = 1; 
            }
        }
    }

    f.FOLLOW[0][f.dollarIdx] = 1;
    changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < g.num_productions; i++) {
            int lhs = getIdx(f.nonTerminals, f.num_nonTerminals, g.rules[i][0]);
            for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
                if (!isNonTerm(g.rules[i][j])){
                    continue;
                }
                int B = getIdx(f.nonTerminals, f.num_nonTerminals, g.rules[i][j]);
                int k = j + 1, nullable_flag = 1;
                while (strlen(g.rules[i][k]) > 0) {
                    if (!isNonTerm(g.rules[i][k])) {
                        int tokid = getIdx(f.terminals, f.num_terminals, g.rules[i][k]);
                        if (!f.FOLLOW[B][tokid]) { 
                            f.FOLLOW[B][tokid] = 1; 
                            changed = 1; 
                        }
                        nullable_flag = 0; 
                        break;
                    }
                    int C = getIdx(f.nonTerminals, f.num_nonTerminals, g.rules[i][k]);
                    for (int t = 0; t < f.num_terminals; t++)
                        if (t != f.epsIdx && f.FIRST[C][t] && !f.FOLLOW[B][t]) { 
                            f.FOLLOW[B][t] = 1; 
                            changed = 1; 
                        }
                    if (!f.FIRST[C][f.epsIdx]) { 
                        nullable_flag = 0; 
                        break; 
                    }
                    k++;
                }
                if (nullable_flag)
                    for (int t = 0; t < f.num_terminals; t++)
                        if (f.FOLLOW[lhs][t] && !f.FOLLOW[B][t]) { 
                            f.FOLLOW[B][t] = 1; 
                            changed = 1; 
                        }
            }
        }
    }
    return f;
}

// parse table creation
void makeParseTable(FirstAndFollow f, table t) {
    for (int i = 0; i < MAX_SYMBOLS; i++){
        for (int j = 0; j < MAX_SYMBOLS; j++){
            t[i][j] = -1;
        } 
    }
        
    for (int i = 0; i < G.num_productions; i++) {
        int parse_row = getIdx(f.nonTerminals, f.num_nonTerminals, G.rules[i][0]);
        int firstSet[MAX_SYMBOLS] = {0};
        int isNullable = 1;
        for (int j = 1; strlen(G.rules[i][j]) > 0; j++) {
            char *s = G.rules[i][j];
            if (strcmp(s, "eps") == 0){
                 break;
            }
            if (!isNonTerm(s)) {
                firstSet[getIdx(f.terminals, f.num_terminals, s)] = 1;
                isNullable = 0; 
                break;
            }
            int parse_col = getIdx(f.nonTerminals, f.num_nonTerminals, s);
            for (int k = 0; k < f.num_terminals; k++){
                if (k != f.epsIdx && f.FIRST[parse_col][k]){
                    firstSet[k] = 1;
                } 
            }
            if (!f.FIRST[parse_col][f.epsIdx]) { 
                isNullable = 0; 
                break; 
            }
        }
        for (int k = 0; k < f.num_terminals; k++) {
            if (firstSet[k]){
                t[parse_row][k] = i;
            } 
        }
        if (isNullable)
            for (int k = 0; k < f.num_terminals; k++){
                if (f.FOLLOW[parse_row][k] && t[parse_row][k] == -1){
                    t[parse_row][k] = i;
                }  
            }
                
    }
}

// error handling part
#define MAX_ERRORS 1000
typedef struct {
    int  lineno;
    char message[256];
} ParseError;

static ParseError errorList[MAX_ERRORS];
static int errorCount = 0;

void addError(int lineno, const char *msg) {
    if (errorCount < MAX_ERRORS) {
        errorList[errorCount].lineno = lineno;
        strncpy(errorList[errorCount].message, msg, 255);
        errorList[errorCount].message[255] = '\0';
        errorCount++;
    }
}

void printAllErrors() {
    if (errorCount == 0){
        return;
    } 
    printf("\nLIST OF SYNTAX ERRORS (%d)\n", errorCount);
    for (int i = 0; i < errorCount; i++){
        printf("Line %-4d Error: %s\n", errorList[i].lineno, errorList[i].message);
    }
        
    printf("END OF LIST\n");
}

// Check if token is a synch
int isSynchToken(const char *tokenName) {
    const char *synchTokens[] = {
        "TK_SEM", "TK_END", "TK_ENDWHILE", "TK_ENDIF",
        "TK_ENDRECORD", "TK_ENDUNION", "$", NULL
    };
    for (int i = 0; synchTokens[i] != NULL; i++){
        if (strcmp(tokenName, synchTokens[i]) == 0){
            return 1;
        } 
    }
        
    return 0;
}
int inFollowSet(int nonTermIdx, const char *tokenName) {
    int v = getIdx(FF.terminals, FF.num_terminals, tokenName);
    if (v == -1){
        return 0;
    } 
    return FF.FOLLOW[nonTermIdx][v];
}

// parsing with panic mode
typedef struct { parseTree items[STACK_SIZE]; 
    int top;
} Stack;
void push(Stack *s, parseTree n) { 
    s->items[++s->top] = n; 
}
parseTree pop(Stack *s) { 
    if (s->top < 0) return NULL;
    return s->items[s->top--]; 
}
parseTree parsingInputSourceCode(Token tokens[], table t) {

    tree_nodeIdx = 0;
    errorCount = 0;

    Stack s;
    s.top = -1;

    parseTree root = createNode(FF.nonTerminals[0], 0, NULL);
    parseTree dollar = createNode("$", 1, NULL);

    push(&s, dollar);
    push(&s, root);

    int tokenPtr = 0;

    while (s.top >= 0) {

        parseTree X = pop(&s);
        Token *lookahead = &tokens[tokenPtr];

        if (X->isLeaf) {

            /* End of input case */
            if (lookahead->token_id == -1) {

                if (strcmp(X->symbol, "$") == 0) {
                    printf("Input source code is syntactically correct :)\n");
                    return root;
                }

                addError(-1, "Unexpected end of input");
                return NULL;
            }

            if (strcmp(X->symbol, "eps") == 0)
                continue;

            if (strcmp(X->symbol,
                    token_name[lookahead->token_id]) == 0) {

                X->tokenInfo = *lookahead;
                tokenPtr++;
            }
            else {
                addError(lookahead->lineno,
                        "Terminal mismatch");
                tokenPtr++;
            }
        }
        else {

            int row = getIdx(FF.nonTerminals,
                             FF.num_nonTerminals,
                             X->symbol);

            int col = getIdx(FF.terminals,
                 FF.num_terminals,
                 token_name[lookahead->token_id]);

            int ruleIdx =
                (row != -1 && col != -1)
                    ? t[row][col]
                    : -1;

            if (ruleIdx == -1) {
                addError(lookahead->lineno,
                         "No rule in parse table");
                tokenPtr++;
                continue;
            }

            int rhsCount = 0;
            while (strlen(G.rules[ruleIdx][rhsCount + 1]) > 0)
                rhsCount++;

            parseTree children[MAX_SYMBOLS];

            for (int i = 0; i < rhsCount; i++) {
                char *symb = G.rules[ruleIdx][i + 1];

                children[i] = createNode(symb,
                                         !isNonTerm(symb),
                                         X);
                addChild(X, children[i]);
            }

            for (int i = rhsCount - 1; i >= 0; i--)
                push(&s, children[i]);
        }
    }

    if (errorCount == 0) {
        printf("Input source code is syntactically correct :)\n");
        return root;
    }

    printAllErrors();
    return NULL;
}

// parse tree print in order
void inorder_recurse(parseTree node, FILE *out) {
    if (!node) return;

    if (node->firstChild)
        inorder_recurse(node->firstChild, out);

    char lexeme[MAX_LEN] = "----";
    char lineStr[16] = "----";
    char tokenName[MAX_LEN] = "----";
    char valueStr[MAX_LEN] = "----";
    char parentSymb[MAX_LEN];
    char nodeSymb[MAX_LEN] = "----";

    if (node->isLeaf && strcmp(node->symbol, "eps") != 0) {
        strcpy(lexeme, node->tokenInfo.lexeme);
        sprintf(lineStr, "%d", node->tokenInfo.lineno);
        strcpy(tokenName, token_name[node->tokenInfo.token_id]);

        if (node->tokenInfo.token_id == TK_NUM ||
            node->tokenInfo.token_id == TK_RNUM)
        {
            strcpy(valueStr, node->tokenInfo.lexeme);
        }
    }
    else {
        strcpy(nodeSymb, node->symbol);
    }

    strcpy(parentSymb,
           node->parent ? node->parent->symbol : "ROOT");

    fprintf(out, "%-20s | %-6s | %-20s | %-13s | %-26s | %-6s | %-25s\n",
            lexeme, lineStr, tokenName, valueStr,
            parentSymb,
            node->isLeaf ? "yes" : "no",
            nodeSymb);

    if (node->nextSibling)
        inorder_recurse(node->nextSibling, out);
}

void printParseTree(parseTree PT, char *outfile) {
    FILE *out = fopen(outfile, "w");
    if (!out) { 
        printf("Failed to create output file.\n"); 
        return; 
    }

    fprintf(out, "%-20s | %-6s | %-20s | %-13s | %-26s | %-6s | %-25s\n",
            "lexeme", "lineno", "tokenName", "valueIfNumber",
            "parentNodeSymbol", "isLeaf", "NodeSymbol");
    fprintf(out, "%.20s-+-%.6s-+-%.20s-+-%.13s-+-%.26s-+-%.6s-+-%.25s\n",
            "--------------------","------","--------------------",
            "-------------","--------------------------","------",
            "-------------------------");

    inorder_recurse(PT, out);
    fclose(out);
    printf("Parse tree written to '%s'\n", outfile);
}

// main
void printTable(FirstAndFollow f, table t) {
    for (int i = 0; i < f.num_nonTerminals; i++){
        for (int j = 0; j < f.num_terminals; j++){
            if (t[i][j] != -1){
                printf("T[%s][%s] = %d: %s\n", f.nonTerminals[i], f.terminals[j], t[i][j], G.rules[t[i][j]][0]);
            }
                
        }
            
    }
        
}


void main_parser(char *file_buf)
{
    Token rawTokens[MAX_TOKENS];
    Token tokens[MAX_TOKENS];

    if (!get_tokens(file_buf, rawTokens)) {
        printf("Lexical errors found.\n");
        return;
    }

    /* Remove comment tokens */
    int j = 0;
    for (int i = 0; rawTokens[i].lexeme[0] != '\0'; i++) {
        if (rawTokens[i].token_id != TK_COMMENT) {
            tokens[j++] = rawTokens[i];
        }
    }

    /* Mark end */
    tokens[j].token_id = -1;   // special end marker
    tokens[j].lineno   = -1;
    tokens[j].lexeme[0] = '\0';
    readGrammar("grammar.txt");
    FF = ComputeFirstFollow(G);
    makeParseTable(FF, T);

    parseTree tree = parsingInputSourceCode(tokens, T);

    if (tree) {
        printParseTree(tree, "parsetree_output.txt");
    }
}
/*
int main(int argc, char *argv[]) {
    char lexedfile[256];
    if (argc >= 2) {
        strcpy(lexedfile, argv[1]);
    } 
    else {
        printf("Enter path to lexer output file: ");
        if (!fgets(lexedfile, sizeof(lexedfile), stdin)) return 1;
        lexedfile[strcspn(lexedfile, "\r\n")] = 0;
    }

    readGrammar("grammar.txt");
    FF = ComputeFirstFollow(G);
    makeParseTable(FF, T);
    printTable(FF, T);

    printf("\nParsing ->\n");
    parseTree tree = parsingInputSourceCode(lexedfile, T);
    if (tree){
        printParseTree(tree, "parsetree_output.txt");
    } 

    return 0;
}
*/