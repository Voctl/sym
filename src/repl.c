/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tokenizer.h"
#include "parser.h"
#include "eval.h"
#include "environment.h"
#include "linenoise.h"


static int get_history_path(char *path, size_t size){
    const char *home = getenv("HOME");
    if (!home || !home[0])
        return 0;
    int len = snprintf(path, size, "%s/.sym_history", home);
    return len > 0 && (size_t)len < size;
}
static void print_eval_error(EvalStatus status){
    switch (status){
    case EVAL_INVALID_EXPRESSION: puts("error: invalid expression"); break;
    case EVAL_INVALID_NUMBER: puts("error: invalid number"); break;
    case EVAL_UNDEFINED_SYMBOL: puts("error: undefined symbol"); break;
    case EVAL_DIVISION_BY_ZERO: puts("error: division by zero"); break;
    case EVAL_MATH_ERROR: puts("error: math error"); break;
    case EVAL_OUT_OF_MEMORY: puts("error: out of memory"); break;
    case EVAL_UNKNOWN_FUNCTION: puts("error: unknown function"); break;
    case EVAL_ARGUMENT_COUNT: puts("error: invalid number of arguments"); break;
    case EVAL_RECURSION_LIMIT: puts("error: maximum evaluation depth exceeded"); break;
    case EVAL_OK: break;
    }
}
int repl(void){
    char history_path[4096];
    int save_history = get_history_path(history_path, sizeof(history_path));
    linenoiseHistorySetMaxLen(1000);
    if (save_history)
        linenoiseHistoryLoad(history_path);
    Environment env;
    environment_init(&env);
    puts("Welcome to sym programming language REPL");
    puts("A lightweight language for symbolic and numerical mathematics");
    puts("Copyright (c) 2026, Voctl");
    puts("SPDX-License-Identifier: BSD-2-Clause\n");
    char *input;
    while ((input = linenoise("λ> ")) != NULL){
        if (input[0] == '\0'){
            linenoiseFree(input);
            continue;
        }
        linenoiseHistoryAdd(input);
        if (strcmp(input, "exit") == 0 || strcmp(input, "quit") == 0){
            linenoiseFree(input);
            break;
        }
        if (strcmp(input, "denis") == 0){
            puts("Holy Divine Intellect");
            linenoiseFree(input);
            continue;
        }
        Lexer lexer;
        Parser parser;
        lexer_init(&lexer, input);
        parser_init(&parser, &lexer);
        Stmt *stmt = parser_parse_statement(&parser);
        if (!stmt){
            puts("error: invalid statement");
            linenoiseFree(input);
            continue;
        }
        if (parser.current.kind != TOKEN_EOF){
            if (parser.current.kind == TOKEN_INVALID)
                puts("error: invalid token");
            else
                printf("error: unexpected token '%.*s'\n", (int)parser.current.length, parser.current.start);
            stmt_free(stmt);
            linenoiseFree(input);
            continue;
        }
        StmtKind kind = stmt->kind;
        linenoiseFree(input);
        double result;
        EvalStatus status = eval_statement(stmt, &env, &result);
        stmt_free(stmt);
        if (status != EVAL_OK){
            print_eval_error(status);
            continue;
        }
        if (kind == STMT_EXPRESSION)
            printf("%.15g\n", result);
    }
    environment_free(&env);
    if (save_history)
        linenoiseHistorySave(history_path);
    puts("goodbye!");
    return 0;
}
