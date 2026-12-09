/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* parser implementation */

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

/* forward declarations */
static Expr *parse_primary(Parser *parser);
static Expr *parse_power(Parser *parser);
static Expr *parse_unary(Parser *parser);
static Expr *parse_factor(Parser *parser);

/* nusm identfiers and parentheses */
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

/* idk where did i stole this code :p */
static Expr *parse_power(Parser *parser){
    Expr *left = parse_primary(parser);
    if (!left)
        return NULL;
    if (!match(parser, TOKEN_CARET))
        return left;
    Expr *right = parse_unary(parser);
    if (!right) {
        expr_free(left);
        return NULL;
    }
    Expr *expr = expr_binary(BINARY_POW, left, right);
    if (!expr) {
        expr_free(left);
        expr_free(right);
    }
    return expr;
}

/* Unary + and - */
static Expr *parse_unary(Parser *parser){
    UnaryOp op;

    if (match(parser, TOKEN_PLUS))
        op = UNARY_POSITIVE;
    else if (match(parser, TOKEN_MINUS))
        op = UNARY_NEGATIVE;
    else
        return parse_power(parser);
    Expr *operand = parse_unary(parser);
    if (!operand)
        return NULL;
    Expr *expr = expr_unary(op, operand);
    if (!expr)
        expr_free(operand);
    return expr;
}

/* +/- */
static Expr *parse_factor(Parser *parser){
    Expr *left = parse_unary(parser);
    if (!left)
        return NULL;
    while (check(parser, TOKEN_STAR) ||
           check(parser, TOKEN_SLASH)) {
        TokenKind op = parser->current.kind;
        advance(parser);

        Expr *right = parse_unary(parser);

        if (!right) {
            expr_free(left);
            return NULL;
        }
        BinaryOp binary_op =
            (op == TOKEN_STAR) ? BINARY_MUL : BINARY_DIV;

        Expr *expr = expr_binary(binary_op, left, right);

        if (!expr) {
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* addition and subtraction */
static Expr *parse_additive(Parser *parser){
    Expr *left = parse_factor(parser);
    if (!left)
        return NULL;
    while (check(parser, TOKEN_PLUS) ||
           check(parser, TOKEN_MINUS)) {
        TokenKind op = parser->current.kind;
        advance(parser);
        Expr *right = parse_factor(parser);
        if (!right) {
            expr_free(left);
            return NULL;
        }

        BinaryOp binary_op =
            (op == TOKEN_PLUS) ? BINARY_ADD : BINARY_SUB;
        Expr *expr = expr_binary(binary_op, left, right);
        if (!expr) {
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

/* comparison operators: == != < <= > >= */
static Expr *parse_comparison(Parser *parser){
    Expr *left = parse_additive(parser);
    if (!left)
        return NULL;

    while (check(parser, TOKEN_EQ) || check(parser, TOKEN_NEQ) ||
           check(parser, TOKEN_LT) || check(parser, TOKEN_LE) ||
           check(parser, TOKEN_GT) || check(parser, TOKEN_GE)) {
        TokenKind op = parser->current.kind;
        advance(parser);

        Expr *right = parse_additive(parser);
        if (!right) {
            expr_free(left);
            return NULL;
        }

        BinaryOp binary_op;
        switch (op) {
        case TOKEN_EQ:  binary_op = BINARY_EQ; break;
        case TOKEN_NEQ: binary_op = BINARY_NE; break;
        case TOKEN_LT:  binary_op = BINARY_LT; break;
        case TOKEN_LE:  binary_op = BINARY_LE; break;
        case TOKEN_GT:  binary_op = BINARY_GT; break;
        default:        binary_op = BINARY_GE; break;
        }

        Expr *expr = expr_binary(binary_op, left, right);
        if (!expr) {
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        left = expr;
    }
    return left;
}

Expr *parser_parse_expression(Parser *parser){
    return parse_comparison(parser);
}

Stmt *parser_parse_statement(Parser *parser){
    if (match(parser, TOKEN_LET)){
        Token name = parser->current;
        if (!match(parser, TOKEN_IDENT))
            return NULL;
        if (!match(parser, TOKEN_ASSIGN))
            return NULL;
        Expr *initializer = parser_parse_expression(parser);
        if (!initializer)
            return NULL;
        Stmt *stmt = stmt_let(name.start, name.length, initializer);
        if (!stmt)
            expr_free(initializer);
        match(parser, TOKEN_SEMICOLON);
        return stmt;
    }
    Expr *expr = parser_parse_expression(parser);
    if (!expr)
        return NULL;
    Stmt *stmt = stmt_expression(expr);
    if (!stmt)
        expr_free(expr);
    match(parser, TOKEN_SEMICOLON);
    return stmt;
}
