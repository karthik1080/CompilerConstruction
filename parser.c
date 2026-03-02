#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "lexer.h"
#include <stdlib.h>
#include "parser_no.h"

#define MAX_PRODUCTIONS 100
#define MAX_SYMBOLS 130
#define MAX_LEN 80

/* ================= STRUCT ================= */

typedef struct {
    char rules[MAX_PRODUCTIONS][MAX_SYMBOLS][MAX_LEN];
    int productionCount;
} Grammar;

Grammar G;

typedef struct {
    int FIRST[MAX_SYMBOLS][MAX_SYMBOLS];
    int FOLLOW[MAX_SYMBOLS][MAX_SYMBOLS];

    char nonTerminals[MAX_SYMBOLS][MAX_LEN];
    int nonTerminalCount;

    char terminals[MAX_SYMBOLS][MAX_LEN];
    int terminalCount;

    int epsilonIndex;
    int dollarIndex;
} FirstAndFollow;

/* ================= HELPERS ================= */

int isNonTerminal(char *symbol) {
    return symbol[0] == '<';
}


int exists(char arr[][MAX_LEN], int count, char *symbol) {
    for(int i=0; i<count; i++)
        if(strcmp(arr[i], symbol) == 0)
            return 1;
    return 0;
}

void trim(char *str) {
    int len = strlen(str);
    int start = 0;
    while(start < len && isspace(str[start])) start++;

    int end = len - 1;
    while(end >= start && isspace(str[end])) end--;

    int i = 0;
    while(start <= end)
        str[i++] = str[start++];

    str[i] = '\0';
}

/* ================= READ GRAMMAR ================= */

void readGrammar(FILE *fp) {

    G.productionCount = 0;
    memset(G.rules, 0, sizeof(G.rules));

    char line[500];

    while (fgets(line, sizeof(line), fp)) {

        if(strlen(line) <= 1) continue;

        char *arrow = strstr(line, "===>");
        if(arrow == NULL) continue;

        *arrow = '\0';

        char lhs[500];
        strncpy(lhs, line, sizeof(lhs)-1);
        lhs[sizeof(lhs)-1] = '\0';
        trim(lhs);

        char *rhs = arrow + 4;
        trim(rhs);

        char currentAlt[500];
        int k = 0;

        size_t len = strlen(rhs);

        for(size_t i = 0; i <= len; i++) {

            if(rhs[i] == '|' || rhs[i] == '\0') {

                currentAlt[k] = '\0';
                trim(currentAlt);

                int symbolIndex = 0;

                strcpy(G.rules[G.productionCount][symbolIndex++], lhs);

                char temp[500];
                strcpy(temp, currentAlt);

                char *token = strtok(temp, " \t\r\n");

                while(token != NULL && symbolIndex < MAX_SYMBOLS-1) {
                    strcpy(G.rules[G.productionCount][symbolIndex++], token);
                    token = strtok(NULL, " \t\r\n");
                }

                G.rules[G.productionCount][symbolIndex][0] = '\0';
                G.productionCount++;
                k = 0;
            }
            else {
                if(k < 499)
                    currentAlt[k++] = rhs[i];
            }
        }
    }
}

/* ================= SYMBOL COLLECTION ================= */

/*char nonTerminals[MAX_SYMBOLS][MAX_LEN];
int nonTerminalCount = 0;

char terminals[MAX_SYMBOLS][MAX_LEN];
int terminalCount = 0;*/

void collectSymbols(Grammar G, FirstAndFollow *FF) {

    for(int i = 0; i < G.productionCount; i++) {

        if(!exists(FF->nonTerminals, FF->nonTerminalCount, G.rules[i][0])) {
            strcpy(FF->nonTerminals[FF->nonTerminalCount++], G.rules[i][0]);
        }

        for(int j=1; G.rules[i][j][0] != '\0'; j++) {

            char *symbol = G.rules[i][j];

            if(strcmp(symbol, "eps") == 0)
                continue;

            if(isNonTerminal(symbol)) {

                if(!exists(FF->nonTerminals, FF->nonTerminalCount, symbol)) {
                    strcpy(FF->nonTerminals[FF->nonTerminalCount++], symbol);
                }

            } else {

                if(!exists(FF->terminals, FF->terminalCount, symbol)) {
                    strcpy(FF->terminals[FF->terminalCount++], symbol);
                }
            }
        }
    }

    /* Add eps */
    strcpy(FF->terminals[FF->terminalCount], "eps");
    FF->epsilonIndex = FF->terminalCount;
    FF->terminalCount++;

    /* Add $ */
    strcpy(FF->terminals[FF->terminalCount], "$");
    FF->dollarIndex = FF->terminalCount;
    FF->terminalCount++;
    printf("Terminals collected:\n");
    for(int i=0;i<FF->terminalCount;i++)
        printf("%s\n", FF->terminals[i]);
}



/* ================= FIRST COMPUTATION ================= */

int getNonTerminalIndex(FirstAndFollow *FF, char *symbol) {
    for(int i = 0; i < FF->nonTerminalCount; i++)
        if(strcmp(FF->nonTerminals[i], symbol) == 0)
            return i;
    return -1;
}

int getTerminalIndex(FirstAndFollow *FF, char *symbol) {
    for(int i = 0; i < FF->terminalCount; i++)
        if(strcmp(FF->terminals[i], symbol) == 0)
            return i;
    return -1;
}

void initializeFIRST(FirstAndFollow *FF) {
    for(int i=0;i<MAX_SYMBOLS;i++)
        for(int j=0;j<MAX_SYMBOLS;j++)
            FF->FIRST[i][j] = 0;
}

void computeFIRST(Grammar G, FirstAndFollow *FF) {

    int changed = 1;

    while(changed) {

        changed = 0;

        for(int i = 0; i < G.productionCount; i++) {

            int A = getNonTerminalIndex(FF, G.rules[i][0]);

            int j = 1;
            int allNullable = 1;

            while(G.rules[i][j][0] != '\0') {

                char *symbol = G.rules[i][j];

                /* Case 1: epsilon production */
                if(strcmp(symbol, "eps") == 0) {

                    if(!FF->FIRST[A][FF->epsilonIndex]) {
                        FF->FIRST[A][FF->epsilonIndex] = 1;
                        changed = 1;
                    }

                    allNullable = 0;
                    break;
                }

                /* Case 2: terminal */
                if(!isNonTerminal(symbol)) {

                    int t = getTerminalIndex(FF, symbol);

                    if(!FF->FIRST[A][t]) {
                        FF->FIRST[A][t] = 1;
                        changed = 1;
                    }

                    allNullable = 0;
                    break;
                }

                /* Case 3: non-terminal */
                int B = getNonTerminalIndex(FF, symbol);

                for(int k = 0; k < FF->terminalCount; k++) {

                    if(k == FF->epsilonIndex) continue;

                    if(FF->FIRST[B][k] && !FF->FIRST[A][k]) {
                        FF->FIRST[A][k] = 1;
                        changed = 1;
                    }
                }

                if(FF->FIRST[B][FF->epsilonIndex]) {
                    j++;
                } else {
                    allNullable = 0;
                    break;
                }
            }

            if(allNullable) {
                if(!FF->FIRST[A][FF->epsilonIndex]) {
                    FF->FIRST[A][FF->epsilonIndex] = 1;
                    changed = 1;
                }
            }
        }
    }
}
//======================FOLLOW==================================
void initializeFOLLOW(FirstAndFollow *FF) {
    for(int i=0;i<MAX_SYMBOLS;i++)
        for(int j=0;j<MAX_SYMBOLS;j++)
            FF->FOLLOW[i][j] = 0;
}

int addFirstOfSequence(Grammar G, FirstAndFollow *FF,
                       int B, int prodIndex, int startPos) {

    int changed = 0;
    int nullable = 1;

    for(int j = startPos; G.rules[prodIndex][j][0] != '\0'; j++) {

        char *symbol = G.rules[prodIndex][j];

        if(strcmp(symbol, "eps") == 0)
            break;

        /* Terminal */
        if(!isNonTerminal(symbol)) {

            int t = getTerminalIndex(FF, symbol);

            if(!FF->FOLLOW[B][t]) {
                FF->FOLLOW[B][t] = 1;
                changed = 1;
            }

            nullable = 0;
            break;
        }

        /* Non-terminal */
        int C = getNonTerminalIndex(FF, symbol);

        for(int k = 0; k < FF->terminalCount; k++) {

            if(k == FF->epsilonIndex) continue;

            if(FF->FIRST[C][k] && !FF->FOLLOW[B][k]) {
                FF->FOLLOW[B][k] = 1;
                changed = 1;
            }
        }

        if(FF->FIRST[C][FF->epsilonIndex])
            continue;
        else {
            nullable = 0;
            break;
        }
    }

    return nullable ? 2 : (changed ? 1 : 0);
}

void computeFOLLOW(Grammar G, FirstAndFollow *FF) {

    /* Start symbol gets $ */
    FF->FOLLOW[0][FF->dollarIndex] = 1;

    int changed = 1;

    while(changed) {

        changed = 0;

        for(int i=0; i<G.productionCount; i++) {

            int A = getNonTerminalIndex(FF, G.rules[i][0]);

            for(int j=1; G.rules[i][j][0] != '\0'; j++) {

                char *symbol = G.rules[i][j];

                if(!isNonTerminal(symbol)) continue;

                int B = getNonTerminalIndex(FF, symbol);

                /* Case 1: Add FIRST(beta) */
                int k = j+1;
                int nullable = 1;

                while(G.rules[i][k][0] != '\0') {

                    char *next = G.rules[i][k];

                    if(!isNonTerminal(next)) {

                        int t = getTerminalIndex(FF, next);

                        if(!FF->FOLLOW[B][t]) {
                            FF->FOLLOW[B][t] = 1;
                            changed = 1;
                        }

                        nullable = 0;
                        break;
                    }

                    int C = getNonTerminalIndex(FF, next);

                    for(int x=0;x<FF->terminalCount;x++) {

                        if(x == FF->epsilonIndex) continue;

                        if(FF->FIRST[C][x] && !FF->FOLLOW[B][x]) {
                            FF->FOLLOW[B][x] = 1;
                            changed = 1;
                        }
                    }

                    if(FF->FIRST[C][FF->epsilonIndex])
                        k++;
                    else {
                        nullable = 0;
                        break;
                    }
                }

                /* Case 2: beta nullable */
                if(nullable) {

                    for(int x=0;x<FF->terminalCount;x++) {

                        if(FF->FOLLOW[A][x] && !FF->FOLLOW[B][x]) {
                            FF->FOLLOW[B][x] = 1;
                            changed = 1;
                        }
                    }
                }
            }
        }
    }
}


void printFirstAndFollow(FirstAndFollow *FF) {

    for(int i=0;i<FF->nonTerminalCount;i++) {

        printf("FIRST(%s) = { ", FF->nonTerminals[i]);
        for(int j=0;j<FF->terminalCount;j++)
            if(FF->FIRST[i][j])
                printf("%s ", FF->terminals[j]);
        printf("}\n");

        printf("FOLLOW(%s) = { ", FF->nonTerminals[i]);
        for(int j=0;j<FF->terminalCount;j++)
            if(FF->FOLLOW[i][j])
                printf("%s ", FF->terminals[j]);
        printf("}\n\n");
    }
}

//==================Parse Table===========
int parseTable[MAX_SYMBOLS][MAX_SYMBOLS];
int addFirstOfRHS(Grammar G, FirstAndFollow *FF,
                  int prodIndex, int *result)
{
    int nullable = 1;

    for(int j = 1; G.rules[prodIndex][j][0] != '\0'; j++) {

        char *symbol = G.rules[prodIndex][j];

        if(strcmp(symbol, "eps") == 0) {
            result[FF->epsilonIndex] = 1;
            return 1;
        }

        if(!isNonTerminal(symbol)) {
            int t = getTerminalIndex(FF, symbol);
            result[t] = 1;
            return 0;
        }

        int B = getNonTerminalIndex(FF, symbol);

        for(int k=0; k<FF->terminalCount; k++) {
            if(k == FF->epsilonIndex) continue;
            if(FF->FIRST[B][k])
                result[k] = 1;
        }

        if(!FF->FIRST[B][FF->epsilonIndex])
            return 0;
    }

    return nullable;
}
void createParseTable(Grammar G,
                      FirstAndFollow *FF,
                      int parseTable[MAX_SYMBOLS][MAX_SYMBOLS])
{
    /* Initialize table */
    for(int i=0;i<MAX_SYMBOLS;i++)
        for(int j=0;j<MAX_SYMBOLS;j++)
            parseTable[i][j] = -1;

    for(int i=0; i<G.productionCount; i++) {

        int A = getNonTerminalIndex(FF, G.rules[i][0]);

        int firstSet[MAX_SYMBOLS] = {0};

        int nullable = addFirstOfRHS(G, FF, i, firstSet);

        /* Case 1: FIRST(alpha) - eps */
        for(int t=0; t<FF->terminalCount; t++) {

            if(t == FF->epsilonIndex) continue;

            if(firstSet[t]) {

                if(parseTable[A][t] != -1) {
                    printf("LL(1) conflict at (%s, %s)\n",
                           FF->nonTerminals[A],
                           FF->terminals[t]);
                }

                parseTable[A][t] = i;
            }
        }

        /* Case 2: If nullable */
        if(nullable || firstSet[FF->epsilonIndex]) {

            for(int t=0; t<FF->terminalCount; t++) {

                if(FF->FOLLOW[A][t]) {

                    if(parseTable[A][t] != -1) {
                        printf("LL(1) conflict at (%s, %s)\n",
                               FF->nonTerminals[A],
                               FF->terminals[t]);
                    }

                    parseTable[A][t] = i;
                }
            }
        }
    }
}
void printParseTable(FirstAndFollow *FF,int parseTable[MAX_SYMBOLS][MAX_SYMBOLS])
{
    for(int i=0; i<FF->nonTerminalCount; i++) {

        for(int j=0; j<FF->terminalCount; j++) {

            if(parseTable[i][j] != -1) {

                printf("M[%s, %s] = Production %d\n",
                       FF->nonTerminals[i],
                       FF->terminals[j],
                       parseTable[i][j]);
            }
        }
    }
}

//================== preditive parser =========

typedef struct parseTreeNode {
    int isLeaf;                       // 1 = terminal
    char symbol[MAX_LEN];             // store grammar symbol as string
    Token tk;                         // valid only if leaf
    struct parseTreeNode *parent;
    struct parseTreeNode *child;
    struct parseTreeNode *sibling;
} parseTreeNode;

typedef struct StackNode {
    char symbol[MAX_LEN];
    struct parseTreeNode *treeNode;
    struct StackNode *next;
} StackNode;

StackNode* push(StackNode *top, char *symbol, parseTreeNode *node) {
    StackNode *newNode = malloc(sizeof(StackNode));
    strcpy(newNode->symbol, symbol);
    newNode->treeNode = node;
    newNode->next = top;
    return newNode;
}

parseTreeNode* createNode(char *symbol, parseTreeNode *parent) {
    parseTreeNode *node = malloc(sizeof(parseTreeNode));
    strcpy(node->symbol, symbol);
    node->isLeaf = 0;
    node->parent = parent;
    node->child = NULL;
    node->sibling = NULL;
    return node;
}

StackNode* pop(StackNode *top) {
    if(top == NULL) return NULL;
    StackNode *temp = top;
    top = top->next;
    free(temp);
    return top;
}
extern const char* token_name[];

char* tokenIDToString(Token_ID id) {
    return (char*)token_name[id];
}




int isTerminalSymbol(FirstAndFollow *FF, char *symbol) {
    return getTerminalIndex(FF, symbol) != -1;
}

parseTreeNode* parseInputSourceCode(char *testcaseFile,
                                    Grammar G,
                                    FirstAndFollow *FF,
                                    int parseTable[MAX_SYMBOLS][MAX_SYMBOLS])
{
    Token tokens[10000];
    int tokenCount = 0;

    if(!get_tokens(testcaseFile, tokens)) {
        printf("Lexical errors found.\n");
        return NULL;
    }

    tokens[tokenCount].token_id = -1;
    strcpy(tokens[tokenCount].lexeme, "$");

    int tokenIndex = 0;

    StackNode *stack = NULL;

    /* Create root */
    parseTreeNode *root = createNode(G.rules[0][0], NULL);

    stack = push(stack, "$", NULL);
    stack = push(stack, G.rules[0][0], root);

    while(stack != NULL) {

        StackNode *topStack = stack;
        char topSymbol[MAX_LEN];
        strcpy(topSymbol, topStack->symbol);

        parseTreeNode *currentTreeNode = topStack->treeNode;

        Token currentToken = tokens[tokenIndex];

        /* If $ */
        if(strcmp(topSymbol, "$") == 0) {
            if(currentToken.token_id == -1) {
                printf("Input source code is syntactically correct...........\n");
                return root;
            } else {
                printf("Syntax Error: extra input\n");
                return NULL;
            }
        }

        /* If terminal */
        if(!isNonTerminal(topSymbol)) {

            if(strcmp(topSymbol, token_name[currentToken.token_id]) == 0) {

                currentTreeNode->isLeaf = 1;
                currentTreeNode->tk = currentToken;

                stack = pop(stack);
                tokenIndex++;
            }
            else {
                printf("Syntax Error at line %d\n", currentToken.lineno);
                return NULL;
            }
        }

        /* If non-terminal */
        else {

            int A = getNonTerminalIndex(FF, topSymbol);
            int t = getTerminalIndex(FF, token_name[currentToken.token_id]);

            int prodIndex = parseTable[A][t];

            if(prodIndex == -1) {
                printf("Syntax Error at line %d\n", currentToken.lineno);
                return NULL;
            }

            stack = pop(stack);

            /* Count RHS */
            int count = 0;
            while(G.rules[prodIndex][count+1][0] != '\0')
                count++;

            parseTreeNode *prevChild = NULL;

            /* Create children LEFT → RIGHT */
            for(int i = 1; i <= count; i++) {

                if(strcmp(G.rules[prodIndex][i], "eps") == 0) {

                    parseTreeNode *epsNode =
                        createNode("eps", currentTreeNode);
                    epsNode->isLeaf = 1;

                    currentTreeNode->child = epsNode;
                    continue;
                }

                parseTreeNode *child =
                    createNode(G.rules[prodIndex][i], currentTreeNode);

                if(prevChild == NULL)
                    currentTreeNode->child = child;
                else
                    prevChild->sibling = child;

                prevChild = child;
            }

            /* Push children RIGHT → LEFT */
            parseTreeNode *child = currentTreeNode->child;
            parseTreeNode *children[100];
            int c = 0;

            while(child != NULL) {
                children[c++] = child;
                child = child->sibling;
            }

            for(int i = c-1; i >= 0; i--) {
                if(strcmp(children[i]->symbol, "eps") != 0)
                    stack = push(stack,
                                 children[i]->symbol,
                                 children[i]);
            }
        }
    }

    return NULL;
}
void inorderTraversal(parseTreeNode *node, FILE *fp);
void printParseTree(parseTreeNode *root, char *outfile)
{
    FILE *fp = fopen(outfile, "w");
    if(fp == NULL) {
        printf("Could not open output file\n");
        return;
    }

    inorderTraversal(root, fp);

    fclose(fp);
}

void inorderTraversal(parseTreeNode *node, FILE *fp)
{
    if(node == NULL)
        return;

    parseTreeNode *child = node->child;

    while(child != NULL) {
        inorderTraversal(child, fp);
        child = child->sibling;
    }

    char parentSymbol[MAX_LEN];

    if(node->parent == NULL)
        strcpy(parentSymbol, "ROOT");
    else
        strcpy(parentSymbol, node->parent->symbol);

    fprintf(fp,
        "%-15s %-10d %-15s %-15s %-20s %-5s %-20s\n",
        node->isLeaf ? node->tk.lexeme : "----",
        node->isLeaf ? node->tk.lineno : 0,
        node->isLeaf ? token_name[node->tk.token_id] : "----",
        (node->isLeaf &&
         (node->tk.token_id == TK_NUM ||
          node->tk.token_id == TK_RNUM))
         ? node->tk.lexeme : "----",
        parentSymbol,
        node->isLeaf ? "yes" : "no",
        node->symbol
    );
}

/* ================= MAIN ================= */

void ComputeFirstAndFollowSets(Grammar G, FirstAndFollow *FF) {

    /* Reset counts */
    FF->nonTerminalCount = 0;
    FF->terminalCount = 0;
    FF->epsilonIndex = -1;
    FF->dollarIndex = -1;

    /* Collect symbols */
    collectSymbols(G, FF);

    /* Initialize FIRST */
    initializeFIRST(FF);
    computeFIRST(G, FF);

    /* Initialize FOLLOW */
    initializeFOLLOW(FF);
    computeFOLLOW(G, FF);
}

int main_parser(char *file_buf) {

    FirstAndFollow FF;

    FILE *fp = fopen("grammar.txt", "r");
    readGrammar(fp);
    fclose(fp);

    ComputeFirstAndFollowSets(G, &FF);

    //printFirstAndFollow(&FF);
    int parseTable[MAX_SYMBOLS][MAX_SYMBOLS];

    createParseTable(G, &FF, parseTable);

    //printParseTable(&FF, parseTable);

    parseInputSourceCode(file_buf, G, &FF, parseTable);

    return 0;
}

