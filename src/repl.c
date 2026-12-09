/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "tokenizer.h"
#include "parser.h"
#include "eval.h"

#define MAX_INPUT 1024
void takeInput(char *input){
    printf("λ> ");
    fflush(stdout);
    if (fgets(input, MAX_INPUT, stdin) == NULL) {
        printf("\n");
        exit(0);
    }
    input[strcspn(input, "\n")] = '\0';
}
static void print_eval_error(EvalStatus status){
    switch (status) {
    case EVAL_INVALID_EXPRESSION: puts("error: invalid expression"); break;
    case EVAL_INVALID_NUMBER: puts("error: invalid number"); break;
    case EVAL_UNDEFINED_SYMBOL: puts("error: undefined symbol"); break;
    case EVAL_DIVISION_BY_ZERO: puts("error: division by zero"); break;
    case EVAL_MATH_ERROR: puts("error: math error"); break;
    case EVAL_OK: break;
    }
}
int repl(void){
    char input[MAX_INPUT];
    puts("Welcome to sym programming language REPL");
    puts("A lightweight language for symbolic and numerical mathematics");
    puts("Copyright (c) 2026, Voctl");
    puts("SPDX-License-Identifier: BSD-2-Clause\n");
    while (1) {
        takeInput(input);
        if (strlen(input) == 0)
            continue;
        if (strcmp(input, "exit") == 0 || strcmp(input, "quit") == 0)
            break;
        if (strcmp(input, "denis") == 0) {
            puts("Holy Divine Intellect");
            continue;
        }
        Lexer lexer;
        Parser parser;
        lexer_init(&lexer, input);
        parser_init(&parser, &lexer);
        Expr *expr = parser_parse_expression(&parser);
        if (!expr) {
            puts("error: invalid expression");
            continue;
        }
        if (parser.current.kind != TOKEN_EOF) {
            if (parser.current.kind == TOKEN_INVALID)
                puts("error: invalid token");
            else
                printf("error: unexpected token '%.*s'\n", (int)parser.current.length, parser.current.start);
            expr_free(expr);
            continue;
        }
        double result;
        EvalStatus status = eval_expression(expr, &result);
        expr_free(expr);
        if (status != EVAL_OK) {
            print_eval_error(status);
            continue;
        }
        printf("%.15g\n", result);
    }
    puts("goodbye!");
    return 0;
}
