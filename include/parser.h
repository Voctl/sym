/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* parser interface */

#ifndef PARSER_H
#define PARSER_H

#include <string.h>
#include "tokenizer.h"
#include "ast.h"

typedef struct {
    Lexer *lexer;
    Token current;
    size_t error_line;
    size_t error_column;
    const char *error_message;
    char error_buffer[192];
} Parser;

void parser_init(Parser *parser, Lexer *lexer);
Expr *parser_parse_expression(Parser *parser);
Stmt *parser_parse_statement(Parser *parser);

#endif
