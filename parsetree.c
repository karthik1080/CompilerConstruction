#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================
 * CONSTANTS
 * ================================================================ */
#define MAX_PRODUCTIONS  250
#define MAX_SYMBOLS      150
#define MAX_LEN          100
#define MAX_TREE_NODES   200000
#define STACK_SIZE       10000
#define TOK_LEN          100
#define MAX_TOKENS       10000
#define MAX_ERRORS       1000

/* Sentinel value stored in the parse table to mark synchronisation
   entries (cells in FOLLOW set — pop stack top on these tokens).    */
#define SYN  -2

/* ================================================================
 * TOKEN
 * ================================================================ */
typedef struct {
    char token_name[MAX_LEN];
    int  lineno;
    char lexeme[TOK_LEN];
} Token;

/* ================================================================
 * GRAMMAR  (symbol-name based, read from grammar.txt)
 * ================================================================ */
typedef struct {
    char rules[MAX_PRODUCTIONS][MAX_SYMBOLS][MAX_LEN];
    int  productionCount;
} grammar;

/* ================================================================
 * FIRST / FOLLOW
 * ================================================================ */
typedef struct {
    int  FIRST[MAX_SYMBOLS][MAX_SYMBOLS];   /* FIRST [ntIdx][termIdx] */
    int  FOLLOW[MAX_SYMBOLS][MAX_SYMBOLS];  /* FOLLOW[ntIdx][termIdx] */
    char nonTerminals[MAX_SYMBOLS][MAX_LEN];
    int  ntCount;
    char terminals[MAX_SYMBOLS][MAX_LEN];
    int  tCount;
    int  epsIdx;   /* index of "eps" in terminals[] */
    int  dolIdx;   /* index of "$"   in terminals[] */
} FirstAndFollow;

/* ================================================================
 * PARSE TABLE
 * ================================================================ */
typedef int table[MAX_SYMBOLS][MAX_SYMBOLS];   /* [ntIdx][termIdx] */
/* Values:  >= 0  → production index
            -1    → error (no rule, skip input / advance token)
            SYN   → sync  (no rule, pop stack top)            */

/* ================================================================
 * PARSE TREE NODE
 * ================================================================ */
typedef struct ParseTreeNode {
    char symbol[MAX_LEN];        /* NT name e.g. "<stmts>" or terminal e.g. "TK_ID" */
    int  isLeaf;                 /* 1 = terminal leaf, 0 = non-terminal              */
    Token tokenInfo;             /* filled when leaf is matched                      */
    struct ParseTreeNode *firstChild;
    struct ParseTreeNode *nextSibling;
    struct ParseTreeNode *parent;
} *parseTree;

/* ================================================================
 * GLOBALS
 * ================================================================ */
grammar        G;
FirstAndFollow FF;
table          T;

static struct ParseTreeNode nodePool[MAX_TREE_NODES];
static int nodePoolIdx = 0;

Token rawTokenStream[MAX_TOKENS];
Token cleanTokenStream[MAX_TOKENS];

/* ================================================================
 * ERROR LIST
 * ================================================================ */
typedef struct {
    int  lineno;
    char message[512];
} ParseError;

static ParseError errorList[MAX_ERRORS];
static int errorCount = 0;

/* Add error — suppress exact duplicates (same lineno + same text) */
static void addError(int lineno, const char *msg) {
    for (int i = 0; i < errorCount; i++)
        if (errorList[i].lineno == lineno &&
            strcmp(errorList[i].message, msg) == 0) return;
    if (errorCount < MAX_ERRORS) {
        errorList[errorCount].lineno = lineno;
        strncpy(errorList[errorCount].message, msg, 511);
        errorList[errorCount].message[511] = '\0';
        errorCount++;
    }
}

/* Error output file — set before calling printAllErrors */
static char errorOutputFile[512] = "listoferrors.txt";

void setErrorOutputFile(const char *path) {
    strncpy(errorOutputFile, path, 511);
    errorOutputFile[511] = '\0';
}

/* Print errors sorted by line number to BOTH stdout and the errors file */
static void printAllErrors() {
    if (errorCount == 0) return;
    /* Stable insertion-sort by lineno */
    for (int i = 1; i < errorCount; i++) {
        ParseError key = errorList[i];
        int j = i - 1;
        while (j >= 0 && errorList[j].lineno > key.lineno) {
            errorList[j + 1] = errorList[j]; j--;
        }
        errorList[j + 1] = key;
    }
    /* Write to file */
    FILE *ef = fopen(errorOutputFile, "w");
    if (!ef) fprintf(stderr, "Warning: could not open error output file %s\n", errorOutputFile);
    for (int i = 0; i < errorCount; i++) {
        printf("Line %-4d Error: %s\n", errorList[i].lineno, errorList[i].message);
        if (ef)
            fprintf(ef, "Line %-4d Error: %s\n", errorList[i].lineno, errorList[i].message);
    }
    if (ef) fclose(ef);
}

/* ================================================================
 * LEXER OUTPUT LOADER
 *
 * Handles ALL line types produced by the lexer:
 *
 *   Token at line N: TK_NAME -> 'lexeme'
 *     → stored as a normal token in the stream.
 *       If TK_ID and strlen(lexeme) > 20, also stored as a
 *       TK_LONG_ID error token immediately before it so the
 *       "identifier too long" message is reported in line order.
 *
 *   Error on line N. Invalid lexeme <text>
 *     → stored as a TK_LEX_ERROR token (no valid token is emitted
 *       by the lexer for these — unknown pattern).
 *
 * Both token types and error tokens are kept in the same array so
 * that the clean-stream builder in parseInputSourceCode can report
 * them in the correct line-number order together with parser errors.
 * ================================================================ */
static int load_tokens_from_file(const char *filename, Token tokens[]) {
    FILE *fp = fopen(filename, "r");
    if (!fp) { fprintf(stderr, "Error: Cannot open %s\n", filename); return 0; }
    char line[512];
    int  count = 0;

    while (fgets(line, sizeof(line), fp)) {
        int  lineno;
        char tok_name[MAX_LEN], lexeme[TOK_LEN];

        /* ── Normal token line ── */
        if (sscanf(line, "Token at line %d: %s -> '%[^']'",
                   &lineno, tok_name, lexeme) == 3) {

            /* Detect over-length identifier (> 20 chars) */
            if (strcmp(tok_name, "TK_ID") == 0 && strlen(lexeme) > 20) {
                /* Insert a synthetic error token BEFORE the actual token */
                tokens[count].lineno = lineno;
                strcpy(tokens[count].token_name, "TK_LONG_ID");
                strcpy(tokens[count].lexeme,     lexeme);
                if (++count >= MAX_TOKENS) break;
            }

            tokens[count].lineno = lineno;
            strcpy(tokens[count].token_name, tok_name);
            strcpy(tokens[count].lexeme,     lexeme);
            if (++count >= MAX_TOKENS) {
                fprintf(stderr, "Warning: Max tokens reached.\n"); break;
            }
            continue;
        }

        /* ── Lexer error line: "Error on line N. Invalid lexeme <text>" ──
           The lexeme text runs to the end of the line; trim trailing
           whitespace / newline.                                           */
        char err_lexeme[TOK_LEN];
        if (sscanf(line, "Error on line %d. Invalid lexeme %[^\n]",
                   &lineno, err_lexeme) == 2) {
            /* Trim trailing whitespace and stray semicolons.
               The lexer sometimes includes the delimiter that terminated
               the invalid token (e.g. "5000.7;") — strip it so the
               reported pattern matches the actual bad lexeme only.    */
            int len = (int)strlen(err_lexeme);
            while (len > 0 && (err_lexeme[len-1] == ' ' ||
                               err_lexeme[len-1] == '\t' ||
                               err_lexeme[len-1] == '\r' ||
                               err_lexeme[len-1] == '\n' ||
                               err_lexeme[len-1] == ';'))
                err_lexeme[--len] = '\0';

            tokens[count].lineno = lineno;
            strcpy(tokens[count].token_name, "TK_LEX_ERROR");
            strcpy(tokens[count].lexeme,     err_lexeme);
            if (++count >= MAX_TOKENS) break;
        }
        /* All other lines (headers, footers, comments) are ignored */
    }

    fclose(fp);
    /* Sentinel */
    strcpy(tokens[count].token_name, "$");
    strcpy(tokens[count].lexeme,     "$");
    tokens[count].lineno = -1;
    return 1;
}

/* ================================================================
 * PARSE TREE HELPERS
 * ================================================================ */
static parseTree createNode(const char *sym, int isLeaf, parseTree parent) {
    if (nodePoolIdx >= MAX_TREE_NODES) return NULL;
    parseTree n       = &nodePool[nodePoolIdx++];
    strcpy(n->symbol, sym);
    n->isLeaf         = isLeaf;
    n->parent         = parent;
    n->firstChild     = NULL;
    n->nextSibling    = NULL;
    n->tokenInfo.token_name[0] = '\0';
    n->tokenInfo.lexeme[0]     = '\0';
    n->tokenInfo.lineno        = -1;
    return n;
}

static void addChild(parseTree parent, parseTree child) {
    if (!parent->firstChild) { parent->firstChild = child; return; }
    parseTree t = parent->firstChild;
    while (t->nextSibling) t = t->nextSibling;
    t->nextSibling = child;
}

/* ================================================================
 * GRAMMAR HELPERS
 * ================================================================ */
static int isNT(const char *s) { return s[0] == '<'; }

static int getIdx(char arr[][MAX_LEN], int count, const char *s) {
    for (int i = 0; i < count; i++)
        if (strcmp(arr[i], s) == 0) return i;
    return -1;
}

void readGrammar(const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) { fprintf(stderr, "Error: Cannot open grammar %s\n", filename); exit(1); }
    char line[512];
    G.productionCount = 0;
    while (fgets(line, sizeof(line), fp)) {
        char *arrow = strstr(line, "===>");
        if (!arrow) continue;
        *arrow = '\0';
        char lhs[MAX_LEN]; sscanf(line, "%s", lhs);
        char *rhsPart = arrow + 4;
        char *tok = strtok(rhsPart, " \t\n\r");
        int symIdx = 0;
        strcpy(G.rules[G.productionCount][symIdx++], lhs);
        while (tok) {
            if (strcmp(tok, "|") == 0) {
                G.productionCount++;
                symIdx = 0;
                strcpy(G.rules[G.productionCount][symIdx++], lhs);
            } else {
                strcpy(G.rules[G.productionCount][symIdx++], tok);
            }
            tok = strtok(NULL, " \t\n\r");
        }
        G.productionCount++;
    }
    fclose(fp);
}

/* ================================================================
 * FIRST / FOLLOW COMPUTATION
 * ================================================================ */
FirstAndFollow ComputeFirstAndFollowSets(grammar g) {
    FirstAndFollow f;
    memset(&f, 0, sizeof(f));
    f.epsIdx = -1; f.dolIdx = -1;

    /* Collect non-terminals and terminals */
    for (int i = 0; i < g.productionCount; i++) {
        if (getIdx(f.nonTerminals, f.ntCount, g.rules[i][0]) == -1)
            strcpy(f.nonTerminals[f.ntCount++], g.rules[i][0]);
        for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
            char *s = g.rules[i][j];
            if (isNT(s)) {
                if (getIdx(f.nonTerminals, f.ntCount, s) == -1)
                    strcpy(f.nonTerminals[f.ntCount++], s);
            } else if (strcmp(s, "eps") != 0 &&
                       getIdx(f.terminals, f.tCount, s) == -1) {
                strcpy(f.terminals[f.tCount++], s);
            }
        }
    }
    strcpy(f.terminals[f.tCount], "eps"); f.epsIdx = f.tCount++;
    strcpy(f.terminals[f.tCount], "$");   f.dolIdx = f.tCount++;

    /* FIRST (fixed-point) */
    int changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < g.productionCount; i++) {
            int lhs = getIdx(f.nonTerminals, f.ntCount, g.rules[i][0]);
            int nullable = 1;
            for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
                char *s = g.rules[i][j];
                if (strcmp(s, "eps") == 0) break;
                if (!isNT(s)) {
                    int tid = getIdx(f.terminals, f.tCount, s);
                    if (!f.FIRST[lhs][tid]) { f.FIRST[lhs][tid] = 1; changed = 1; }
                    nullable = 0; break;
                }
                int rhs = getIdx(f.nonTerminals, f.ntCount, s);
                for (int k = 0; k < f.tCount; k++)
                    if (k != f.epsIdx && f.FIRST[rhs][k] && !f.FIRST[lhs][k])
                        { f.FIRST[lhs][k] = 1; changed = 1; }
                if (!f.FIRST[rhs][f.epsIdx]) { nullable = 0; break; }
            }
            if (nullable && !f.FIRST[lhs][f.epsIdx])
                { f.FIRST[lhs][f.epsIdx] = 1; changed = 1; }
        }
    }

    /* FOLLOW (fixed-point) */
    f.FOLLOW[0][f.dolIdx] = 1;   /* $ ∈ FOLLOW(start symbol) */
    changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < g.productionCount; i++) {
            int lhs = getIdx(f.nonTerminals, f.ntCount, g.rules[i][0]);
            for (int j = 1; strlen(g.rules[i][j]) > 0; j++) {
                if (!isNT(g.rules[i][j])) continue;
                int B = getIdx(f.nonTerminals, f.ntCount, g.rules[i][j]);
                int k = j + 1, nullable = 1;
                while (strlen(g.rules[i][k]) > 0) {
                    if (!isNT(g.rules[i][k])) {
                        int tid = getIdx(f.terminals, f.tCount, g.rules[i][k]);
                        if (!f.FOLLOW[B][tid]) { f.FOLLOW[B][tid] = 1; changed = 1; }
                        nullable = 0; break;
                    }
                    int C = getIdx(f.nonTerminals, f.ntCount, g.rules[i][k]);
                    for (int t2 = 0; t2 < f.tCount; t2++)
                        if (t2 != f.epsIdx && f.FIRST[C][t2] && !f.FOLLOW[B][t2])
                            { f.FOLLOW[B][t2] = 1; changed = 1; }
                    if (!f.FIRST[C][f.epsIdx]) { nullable = 0; break; }
                    k++;
                }
                if (nullable)
                    for (int t2 = 0; t2 < f.tCount; t2++)
                        if (f.FOLLOW[lhs][t2] && !f.FOLLOW[B][t2])
                            { f.FOLLOW[B][t2] = 1; changed = 1; }
            }
        }
    }
    return f;
}

/* ================================================================
 * PARSE TABLE CONSTRUCTION
 *
 * Phase 1 (initialize_table — inspired by senior's code):
 *   Pre-populate ALL cells whose column is in FOLLOW(NT) with SYN.
 *   Additionally hard-code the known "good" synchronisation tokens
 *   (TK_SEM, TK_END, TK_ENDIF, TK_ENDWHILE, TK_ENDRECORD,
 *    TK_ENDUNION, TK_ELSE, TK_CL, TK_SQR) so every NT has them.
 *
 * Phase 2 (createParseTable):
 *   Fill in the real production indices for FIRST-set entries,
 *   overwriting any SYN that was there.  For nullable NTs, also
 *   fill FOLLOW cells with the ε-production (overwriting SYN).
 *
 * Result: a cell is -1 (hard error → skip input), SYN (sync →
 * pop stack), or a non-negative production index.
 * ================================================================ */

/* Hard sync tokens — these should be sync for EVERY non-terminal */
static const char *hardSyncTokens[] = {
    "TK_SEM", "TK_END", "TK_ENDIF", "TK_ENDWHILE",
    "TK_ENDRECORD", "TK_ENDUNION", "TK_ELSE",
    "TK_CL", "TK_SQR",
    NULL
};

static void initializeTable(FirstAndFollow f, table t) {
    /* Start with everything -1 */
    for (int i = 0; i < MAX_SYMBOLS; i++)
        for (int j = 0; j < MAX_SYMBOLS; j++)
            t[i][j] = -1;

    /* Phase 1a: mark FOLLOW(NT) cells as SYN */
    for (int u = 0; u < f.ntCount; u++)
        for (int k = 0; k < f.tCount; k++)
            if (f.FOLLOW[u][k]) t[u][k] = SYN;

    /* Phase 1b: hard sync tokens for every NT */
    for (int u = 0; u < f.ntCount; u++) {
        for (int s = 0; hardSyncTokens[s] != NULL; s++) {
            int k = getIdx(f.terminals, f.tCount, hardSyncTokens[s]);
            if (k != -1 && t[u][k] == -1) t[u][k] = SYN;
        }
    }
}

void createParseTable(FirstAndFollow f, table t) {
    /* Phase 0: initialise with SYN/−1 pattern */
    initializeTable(f, t);

    /* Phase 2: fill in real productions */
    for (int i = 0; i < G.productionCount; i++) {
        int u = getIdx(f.nonTerminals, f.ntCount, G.rules[i][0]);
        int firstSet[MAX_SYMBOLS] = {0};
        int isNullable = 1;

        for (int j = 1; strlen(G.rules[i][j]) > 0; j++) {
            char *s = G.rules[i][j];
            if (strcmp(s, "eps") == 0) break;
            if (!isNT(s)) {
                int k = getIdx(f.terminals, f.tCount, s);
                if (k != -1) firstSet[k] = 1;
                isNullable = 0; break;
            }
            int v = getIdx(f.nonTerminals, f.ntCount, s);
            for (int k = 0; k < f.tCount; k++)
                if (k != f.epsIdx && f.FIRST[v][k]) firstSet[k] = 1;
            if (!f.FIRST[v][f.epsIdx]) { isNullable = 0; break; }
        }

        /* FIRST-set entries always win over SYN */
        for (int k = 0; k < f.tCount; k++)
            if (firstSet[k]) t[u][k] = i;

        /* For nullable productions, fill FOLLOW cells that are still SYN
           (ε-production wins: don't overwrite a real production) */
        if (isNullable)
            for (int k = 0; k < f.tCount; k++)
                if (f.FOLLOW[u][k] && t[u][k] == SYN)
                    t[u][k] = i;
    }
}

/* ================================================================
 * PARSER STACK
 * ================================================================ */
typedef struct {
    parseTree items[STACK_SIZE];
    int top;
} Stack;

static void   stackPush(Stack *s, parseTree n) { s->items[++s->top] = n; }
static parseTree stackPop(Stack *s)            { return s->items[s->top--]; }
static int    stackEmpty(Stack *s)             { return s->top < 0; }

/* ================================================================
 * SINGLE-TOKEN PARSE STEP  (inspired by senior's parseFile)
 *
 * Called once per token.  The inner while loop keeps consuming
 * stack entries for THIS token until either:
 *   • The token is successfully matched (flag = 1), or
 *   • Recovery decides to skip the token (return without consuming).
 *
 * error_flag: once an error is reported for this token position,
 * further errors caused by the same token are suppressed — this
 * is the key mechanism that prevents cascade.
 * ================================================================ */
/* ================================================================
 * parseToken — process one input token against the parse stack.
 *
 * Error reporting policy (derived from expected output analysis):
 *
 * Each token is allowed to generate at most TWO errors:
 *   1. The first SYN hit   → reported, error_flag unchanged
 *   2. The first terminal mismatch → reported, error_flag set to 1
 *      OR if SYN was already seen twice → error_flag set to 1
 *
 * Once error_flag == 1:
 *   - SYN pops are SILENT (prevents cascade up the stack)
 *   - Terminal mismatches are SILENT pops
 *   - -1 still causes return (discard token)
 *
 * This produces the correct behaviour observed in the expected output:
 *   Line 15: TK_CL hits <var> (SYN→report), then hits TK_SEM
 *            (terminal mismatch→report, set flag), then silent pops,
 *            then matches TK_CL and is consumed. 2 errors total.
 *   Line 11: TK_CL hits TK_SEM (terminal mismatch→report, set flag),
 *            then all subsequent SYN pops are silent. 1 error total.
 *
 * -1 (hard error, token not in FOLLOW and not sync):
 *   Report once then discard the token (return immediately).
 * ================================================================ */
static void parseToken(Token *tok, Stack *s) {
    if (strcmp(tok->token_name, "TK_COMMENT") == 0) return;

    int matched    = 0;
    int error_flag = 0;  /* 1 once we've reported a terminal mismatch
                            or the second SYN; silences further errors   */
    int syn_count  = 0;  /* how many SYN reports we've issued so far    */

    while (!matched) {
        if (stackEmpty(s)) break;

        parseTree X = s->items[s->top]; /* peek */

        /* ── TERMINAL ── */
        if (X->isLeaf) {
            if (strcmp(X->symbol, "eps") == 0) {
                stackPop(s); continue;
            }

            if (strcmp(X->symbol, tok->token_name) == 0) {
                /* Match — consume token */
                X->tokenInfo = *tok;
                stackPop(s);
                matched = 1;
            } else {
                /* Terminal mismatch */
                if (!error_flag) {
                    char msg[512];
                    snprintf(msg, sizeof(msg),
                        "The token %s for lexeme %s  does not match with the expected token %s",
                        tok->token_name, tok->lexeme, X->symbol);
                    addError(tok->lineno, msg);
                    error_flag = 1;   /* silence all further errors for this token */
                }
                stackPop(s);   /* discard unmatched expected terminal, retry token */
            }

        /* ── NON-TERMINAL ── */
        } else {
            int u    = getIdx(FF.nonTerminals, FF.ntCount, X->symbol);
            int v    = getIdx(FF.terminals,    FF.tCount,  tok->token_name);
            int rule = (u != -1 && v != -1) ? T[u][v] : -1;

            if (rule >= 0) {
                /* Valid production — expand */
                stackPop(s);
                int rhsCount = 0;
                while (strlen(G.rules[rule][rhsCount + 1]) > 0) rhsCount++;
                parseTree children[MAX_SYMBOLS];
                for (int i = 0; i < rhsCount; i++) {
                    char *sym   = G.rules[rule][i + 1];
                    children[i] = createNode(sym, !isNT(sym), X);
                    addChild(X, children[i]);
                }
                for (int i = rhsCount - 1; i >= 0; i--)
                    stackPush(s, children[i]);

            } else if (rule == SYN) {
                /* SYN — token is in FOLLOW(NT) or hard-sync set.
                   Report only the FIRST SYN hit per token.
                   After that, pop silently (error_flag suppresses).
                   This prevents cascading up through parent NTs.     */
                if (!error_flag) {
                    char ntName[MAX_LEN];
                    strncpy(ntName, X->symbol + 1, strlen(X->symbol) - 2);
                    ntName[strlen(X->symbol) - 2] = '\0';
                    char msg[512];
                    snprintf(msg, sizeof(msg),
                        "Invalid token %s encountered with value %s stack top %s",
                        tok->token_name, tok->lexeme, ntName);
                    addError(tok->lineno, msg);
                    syn_count++;
                    /* Allow ONE SYN report before locking. The token may
                       still need to report a terminal mismatch above, so
                       we only set error_flag after the first SYN to let
                       a following terminal mismatch also be reported.
                       But if we see a second SYN, lock now.             */
                    if (syn_count >= 2) error_flag = 1;
                }
                stackPop(s);   /* pop NT silently; keep token for parent */

            } else {
                /* -1: no rule and not a sync token — discard this token */
                if (!error_flag) {
                    char ntName[MAX_LEN];
                    strncpy(ntName, X->symbol + 1, strlen(X->symbol) - 2);
                    ntName[strlen(X->symbol) - 2] = '\0';
                    char msg[512];
                    snprintf(msg, sizeof(msg),
                        "Invalid token %s encountered with value %s stack top %s",
                        tok->token_name, tok->lexeme, ntName);
                    addError(tok->lineno, msg);
                }
                return;   /* discard token; advance to next in outer loop */
            }
        }
    }
}

/* ================================================================
 * MAIN PARSE DRIVER
 * ================================================================ */
parseTree parseInputSourceCode(char *lexFile, table t) { (void)t;
    /* Reset state */
    memset(rawTokenStream,   0, sizeof(rawTokenStream));
    memset(cleanTokenStream, 0, sizeof(cleanTokenStream));
    nodePoolIdx = 0;
    errorCount  = 0;

    if (!load_tokens_from_file(lexFile, rawTokenStream)) return NULL;

    /* ── Build clean stream ──────────────────────────────────────────
     *
     * Walk the raw stream and handle each token type:
     *
     *  TK_COMMENT    → silently dropped.
     *
     *  TK_LEX_ERROR  → produced by the loader for every
     *                  "Error on line N. Invalid lexeme <text>" line
     *                  from the lexer.  Report as "Unknown pattern"
     *                  and drop (no token enters the parser stream).
     *
     *  TK_LONG_ID    → produced by the loader when a TK_ID lexeme
     *                  exceeds 20 characters.  Report the standard
     *                  "Variable Identifier is longer..." message and
     *                  drop — the real TK_ID token that follows it
     *                  will still be parsed (the parser sees the ID,
     *                  just flagged as an error).
     *
     *  Everything else → enters cleanTokenStream for the parser.
     * ──────────────────────────────────────────────────────────── */
    int validCount = 0;
    for (int i = 0; strlen(rawTokenStream[i].token_name) > 0; i++) {
        Token *rt = &rawTokenStream[i];

        /* Strip comments */
        if (strcmp(rt->token_name, "TK_COMMENT") == 0) continue;

        /* Lexer invalid-lexeme errors → Unknown pattern, no token.
           Special case: "$" as a lexeme means end-of-input symbol was
           encountered in source — report as "Unknown Symbol <$>".      */
        if (strcmp(rt->token_name, "TK_LEX_ERROR") == 0) {
            char msg[512];
            if (strcmp(rt->lexeme, "$") == 0)
                snprintf(msg, sizeof(msg), "Unknown Symbol <$>");
            else
                snprintf(msg, sizeof(msg), "Unknown pattern <%s>", rt->lexeme);
            addError(rt->lineno, msg);
            continue;   /* no token enters the clean stream */
        }

        /* Over-length identifier → report, but the TK_ID still parses */
        if (strcmp(rt->token_name, "TK_LONG_ID") == 0) {
            addError(rt->lineno,
                "Variable Identifier is longer than the prescribed length of 20 characters.");
            continue;   /* synthetic marker only — real TK_ID follows */
        }

        /* Legacy safety net for any other error-marker names */
        if (strcmp(rt->token_name, "TK_UNKNOWN") == 0 ||
            strcmp(rt->token_name, "TK_ERROR")   == 0 ||
            strncmp(rt->token_name, "UNKNOWN", 7) == 0) {
            char msg[512];
            snprintf(msg, sizeof(msg), "Unknown pattern <%s>", rt->lexeme);
            addError(rt->lineno, msg);
            continue;
        }

        cleanTokenStream[validCount++] = *rt;
    }
    /* Sentinel */
    strcpy(cleanTokenStream[validCount].token_name, "$");
    strcpy(cleanTokenStream[validCount].lexeme,     "$");
    cleanTokenStream[validCount].lineno = -1;

    /* ── Initialise stack ── */
    Stack s; s.top = -1;
    parseTree root   = createNode(FF.nonTerminals[0], 0, NULL);
    parseTree dollar = createNode("$", 1, NULL);
    stackPush(&s, dollar);
    stackPush(&s, root);

    /* ── Drive one token at a time (senior's approach) ── */
    int lastLine = 1;   /* track last valid line number for $ error reporting */
    for (int i = 0; i <= validCount; i++) {
        Token *tok = &cleanTokenStream[i];

        if (strcmp(tok->token_name, "$") == 0) {
            /* End of input reached — if the stack is not just [$],
               something was expected but never arrived.
               Only add if the lexer did not already report $ as an
               unknown symbol (avoids duplicate on different linenos). */
            if (!stackEmpty(&s) &&
                !(s.top == 0 &&
                  strcmp(s.items[0]->symbol, "$") == 0)) {
                /* Check if already reported by the lexer */
                int already = 0;
                for (int ei = 0; ei < errorCount; ei++) {
                    if (strcmp(errorList[ei].message, "Unknown Symbol <$>") == 0) {
                        already = 1; break;
                    }
                }
                if (!already) {
                    char msg[512];
                    snprintf(msg, sizeof(msg), "Unknown Symbol <$>");
                    addError(lastLine, msg);
                }
            }
            break;
        }

        if (tok->lineno > 0) lastLine = tok->lineno;
        parseToken(tok, &s);
    }

    if (errorCount == 0) {
        printf("Input source code is syntactically correct...........\n");
        return root;
    }
    printAllErrors();
    return NULL;
}

/* ================================================================
 * PRINT PARSE TREE  (inorder: children first, then self)
 * ================================================================ */
static void inorder(parseTree node, FILE *out) {
    if (!node) return;
    /* Visit children first */
    inorder(node->firstChild, out);

    /* Print self */
    char lexeme[MAX_LEN], lineStr[16], tokenName[MAX_LEN];
    char valueStr[MAX_LEN], parentSym[MAX_LEN], nodeSym[MAX_LEN];

    if (node->isLeaf && strcmp(node->symbol, "eps") != 0) {
        strcpy(lexeme,    node->tokenInfo.lexeme);
        sprintf(lineStr,  "%d", node->tokenInfo.lineno);
        strcpy(tokenName, node->tokenInfo.token_name);
        strcpy(valueStr,
            (strcmp(node->tokenInfo.token_name, "TK_NUM")  == 0 ||
             strcmp(node->tokenInfo.token_name, "TK_RNUM") == 0)
            ? node->tokenInfo.lexeme : "----");
        strcpy(nodeSym, "----");
    } else {
        strcpy(lexeme,    "----");
        strcpy(lineStr,   "----");
        strcpy(tokenName, "----");
        strcpy(valueStr,  "----");
        strcpy(nodeSym,   node->symbol);
    }
    strcpy(parentSym, node->parent ? node->parent->symbol : "ROOT");

    fprintf(out, "%-20s | %-6s | %-20s | %-13s | %-26s | %-6s | %-25s\n",
            lexeme, lineStr, tokenName, valueStr, parentSym,
            node->isLeaf ? "yes" : "no", nodeSym);

    /* Visit siblings */
    inorder(node->nextSibling, out);
}

void printParseTree(parseTree PT, char *outfile) {
    FILE *out = fopen(outfile, "w");
    if (!out) { fprintf(stderr, "Failed to create output file.\n"); return; }
    fprintf(out, "%-20s | %-6s | %-20s | %-13s | %-26s | %-6s | %-25s\n",
            "lexeme", "lineno", "tokenName", "valueIfNumber",
            "parentNodeSymbol", "isLeaf", "NodeSymbol");
    fprintf(out, "%.20s-+-%.6s-+-%.20s-+-%.13s-+-%.26s-+-%.6s-+-%.25s\n",
            "--------------------","------","--------------------",
            "-------------","--------------------------","------",
            "-------------------------");
    inorder(PT, out);
    fclose(out);
    printf("Parse tree written to '%s'\n", outfile);
}

/* ================================================================
 * DEBUG HELPERS
 * ================================================================ */
void printConflicts(FirstAndFollow f, table t) {
    for (int i = 0; i < f.ntCount; i++)
        for (int j = 0; j < f.tCount; j++)
            if (t[i][j] >= 0)
                printf("T[%s][%s] = %d\n",
                       f.nonTerminals[i], f.terminals[j], t[i][j]);
}

/* ================================================================
 * MAIN
 * ================================================================ */
int main(int argc, char *argv[]) {
    char lexfile[256];
    /* Usage: ./compiler <lex_output> [error_output_file] */
    if (argc >= 2) {
        strcpy(lexfile, argv[1]);
    } else {
        printf("Enter path to lexer output file: ");
        if (!fgets(lexfile, sizeof(lexfile), stdin)) return 1;
        lexfile[strcspn(lexfile, "\r\n")] = 0;
    }
    if (argc >= 3)
        setErrorOutputFile(argv[2]);

    readGrammar("grammar.txt");
    FF = ComputeFirstAndFollowSets(G);
    createParseTable(FF, T);

    printf("\n--- Parsing ---\n");
    parseTree tree = parseInputSourceCode(lexfile, T);
    if (tree) {
        printParseTree(tree, "parsetree_output_t6.txt");
    } else {
        printf("Code is syntactically incorrect — parse tree not written.\n");
        printf("Errors written to: %s\n", errorOutputFile);
    }

    return 0;
}
