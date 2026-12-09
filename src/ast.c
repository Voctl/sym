/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

/* ast node constructors and cleanup */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

Expr *expr_number(double value){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;

    expr->kind = EXPR_NUMBER;
    expr->as.number = value;

    return expr;
}

Expr *expr_symbol(const char *name){
    Expr *expr = malloc(sizeof(*expr));
    if (!expr)
        return NULL;

    expr->as.symbol = malloc(strlen(name) + 1);
    if (!expr->as.symbol) {
        free(expr);
        return NULL;
    }

    strcpy(expr->as.symbol, name);
    expr->kind = EXPR_SYMBOL;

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
    case EXPR_SYMBOL:
        free(expr->as.symbol);
        break;

    case EXPR_BINARY:
        expr_free(expr->as.binary.left);
        expr_free(expr->as.binary.right);
        break;
    case EXPR_NUMBER:
        break;
    }

    free(expr);
}
