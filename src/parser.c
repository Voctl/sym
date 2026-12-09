/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* parser implementation */

#include <string.h>
#include <stdlib.h>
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


static Expr *parse_primary(Parser *parser){
    Token token = parser->current;
    if (match(parser, TOKEN_NUMBER))
        return expr_number(token.start, token.length);
    if (match(parser, TOKEN_IDENT))
        return expr_symbol(token.start, token.length);
    if (match(parser, TOKEN_LPAREN)) {
        Expr *expr = parser_parse_expression(parser);
        if (!expr || !match(parser, TOKEN_RPAREN)) {
            expr_free(expr);
            return NULL;
        }
        return expr;
    }
    return NULL;
}



Expr *parser_parse_expression(Parser *parser){
    return parse_primary(parser);}
