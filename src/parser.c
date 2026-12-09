/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* parser implementation */

#include <stdio.h>
#include "parser.h"

static void advance(Parser *parser){
    parser->current = lexer_next_token(parser->lexer);
}

static int check(Parser *parser, TokenKind kind){
    return parser->current.kind == kind;
}

static int match(Parser *parser, TokenKind kind){
    if (!check(parser, kind))
        return 0;
    advance(parser);
    return 1;
}

void parser_init(Parser *parser, Lexer *lexer){
    parser->lexer = lexer;
    advance(parser);
}
