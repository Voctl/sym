/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <errno.h>
#include <math.h>
#include "eval.h"
static EvalStatus eval_node(const Expr *expr, double *result){
    if (!expr)
        return EVAL_INVALID_EXPRESSION;
    switch (expr->kind) {
    case EXPR_NUMBER: {
        char *end;
        errno = 0;
        double value = strtod(expr->as.number.lexeme, &end);
        if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(value))
            return EVAL_INVALID_NUMBER;
        *result = value;
        return EVAL_OK;
    }
    case EXPR_SYMBOL:
        return EVAL_UNDEFINED_SYMBOL;
    case EXPR_UNARY: {
        double value;
        EvalStatus status = eval_node(expr->as.unary.operand, &value);
        if (status != EVAL_OK)
            return status;
        if (expr->as.unary.op == UNARY_NEGATIVE)
            value = -value;
        if (!isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    case EXPR_BINARY: {
        double left, right;
        EvalStatus status = eval_node(expr->as.binary.left, &left);
        if (status != EVAL_OK)
            return status;
        status = eval_node(expr->as.binary.right, &right);
        if (status != EVAL_OK)
            return status;
        double value;
        switch (expr->as.binary.op) {
        case BINARY_ADD: value = left + right; break;
        case BINARY_SUB: value = left - right; break;
        case BINARY_MUL: value = left * right; break;
        case BINARY_DIV:
            if (right == 0.0)
                return EVAL_DIVISION_BY_ZERO;
            value = left / right;
            break;
        case BINARY_POW:
            errno = 0;
            value = pow(left, right);
            if (errno == EDOM || errno == ERANGE)
                return EVAL_MATH_ERROR;
            break;
        default:
            return EVAL_INVALID_EXPRESSION;
        }
        if (!isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    }
    return EVAL_INVALID_EXPRESSION;
}
EvalStatus eval_expression(const Expr *expr, double *result){
    if (!result)
        return EVAL_INVALID_EXPRESSION;
    return eval_node(expr, result);
}
