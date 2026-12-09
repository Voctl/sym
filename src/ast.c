/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* ast node constructors and cleanup */

#include <stdlib.h>
#include <string.h>
#include "ast.h"

static char *copy_string(const char *src, size_t length){
    char *str = malloc(length + 1);
    if (!str)
        return NULL;
    memcpy(str, src, length);
    str[length] = '\0';
    return str;
}

Expr *expr_number(const char *lexeme, size_t length){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;
    expr->as.number.lexeme = copy_string(lexeme, length);
    if (!expr->as.number.lexeme) {
        free(expr);
        return NULL;
    }
    expr->kind = EXPR_NUMBER;
    return expr;
}

Expr *expr_symbol(const char *name, size_t length){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;
    expr->as.symbol.name = copy_string(name, length);
    if (!expr->as.symbol.name) {
        free(expr);
        return NULL;
    }
    expr->kind = EXPR_SYMBOL;
    return expr;
}

Expr *expr_unary(UnaryOp op, Expr *operand){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;
    expr->kind = EXPR_UNARY;
    expr->as.unary.op = op;
    expr->as.unary.operand = operand;

    return expr;
}

Expr *expr_binary(BinaryOp op, Expr *left, Expr *right){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;
    expr->kind = EXPR_BINARY;
    expr->as.binary.op = op;
    expr->as.binary.left = left;
    expr->as.binary.right = right;

    return expr;
}

void expr_free(Expr *expr){
    if (!expr)
        return;

    switch (expr->kind) {
    case EXPR_NUMBER:
        free(expr->as.number.lexeme);
        break;

    case EXPR_SYMBOL:
        free(expr->as.symbol.name);
        break;

    case EXPR_UNARY:
        expr_free(expr->as.unary.operand);
        break;

    case EXPR_BINARY:
        expr_free(expr->as.binary.left);
        expr_free(expr->as.binary.right);
        break;
    }
    free(expr);
}
