/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "differentiate.h"
#define MAX_DIFF_DEPTH 256
static Expr *make_number(double value){
    char buffer[64];
    int length = snprintf(buffer, sizeof(buffer), "%.17g", value);
    if (length < 0 || (size_t)length >= sizeof(buffer)) return NULL;
    return expr_number(buffer, (size_t)length);
}
static int number_value(const Expr *expr, double *value){
    if (!expr || expr->kind != EXPR_NUMBER) return 0;
    char *end;
    errno = 0;
    double number = strtod(expr->as.number.lexeme, &end);
    if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(number)) return 0;
    *value = number;
    return 1;
}
static Expr *make_binary(BinaryOp op, Expr *left, Expr *right, DiffStatus *status){
    if (!left || !right){
        expr_free(left);
        expr_free(right);
        if (*status == DIFF_OK)
            *status = DIFF_OUT_OF_MEMORY;
        return NULL;
    }
    Expr *result = expr_binary(op, left, right);
    if (!result){
        expr_free(left);
        expr_free(right);
        *status = DIFF_OUT_OF_MEMORY;
    }
    return result;
}
static Expr *diff_node(const Expr *expr, const char *variable, unsigned depth, DiffStatus *status){
    if (!expr){
        *status = DIFF_INVALID_EXPRESSION;
        return NULL;
    }
    if (depth > MAX_DIFF_DEPTH){
        *status = DIFF_INVALID_EXPRESSION;
        return NULL;
    }
    switch (expr->kind){
    case EXPR_NUMBER: {
        double value;
        if (!number_value(expr, &value)){
            *status = DIFF_INVALID_EXPRESSION;
            return NULL;
        }
        Expr *result = make_number(0.0);
        if (!result) *status = DIFF_OUT_OF_MEMORY;
        return result;
    }
    case EXPR_SYMBOL: {
        Expr *result = make_number(strcmp(expr->as.symbol.name, variable) == 0 ? 1.0 : 0.0);
        if (!result) *status = DIFF_OUT_OF_MEMORY;
        return result;
    }
    case EXPR_UNARY: {
        Expr *operand = diff_node(expr->as.unary.operand, variable, depth + 1, status);
        if (!operand)
            return NULL;
        if (expr->as.unary.op == UNARY_POSITIVE)
            return operand;
        if (expr->as.unary.op != UNARY_NEGATIVE){
            expr_free(operand);
            *status = DIFF_UNSUPPORTED_EXPRESSION;
            return NULL;
        }
        Expr *result = expr_unary(UNARY_NEGATIVE, operand);
        if (!result){
            expr_free(operand);
            *status = DIFF_OUT_OF_MEMORY;
        }
        return result;
    }
    case EXPR_BINARY: {
        if (expr->as.binary.op != BINARY_ADD && expr->as.binary.op != BINARY_SUB){
            *status = DIFF_UNSUPPORTED_EXPRESSION;
            return NULL;
        }
        Expr *left = diff_node(expr->as.binary.left, variable, depth + 1, status);
        if (!left)
            return NULL;
        Expr *right = diff_node(expr->as.binary.right, variable, depth + 1, status);
        if (!right){
            expr_free(left);
            return NULL;
        }
        return make_binary(expr->as.binary.op, left, right, status);
    }
    default:
        *status = DIFF_UNSUPPORTED_EXPRESSION;
        return NULL;
    }
}
DiffStatus expr_differentiate(const Expr *expr, const char *variable, Expr **result){
    if (result)
        *result = NULL;
    if (!expr || !variable || !variable[0] || !result)
        return DIFF_INVALID_EXPRESSION;
    DiffStatus status = DIFF_OK;
    Expr *derivative = diff_node(expr, variable, 0, &status);
    if (!derivative)
        return status == DIFF_OK ? DIFF_UNSUPPORTED_EXPRESSION : status;
    *result = derivative;
    return DIFF_OK;
}
const char *diff_status_string(DiffStatus status){
    switch (status){
    case DIFF_OK: return "ok";
    case DIFF_INVALID_EXPRESSION: return "invalid expression";
    case DIFF_UNSUPPORTED_EXPRESSION: return "unsupported expression";
    case DIFF_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid expression";
}
