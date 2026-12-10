/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "simplify.h"

static Expr *make_number(double value){
    char buffer[64];
    int length = snprintf(buffer, sizeof(buffer), "%.17g", value);
    if (length < 0 || (size_t)length >= sizeof(buffer)) return NULL;
    return expr_number(buffer, (size_t)length);
}
static int number_value(const Expr *expr, double *value){
    if (!expr) return 0;
    if (expr->kind == EXPR_BOOL){
        *value = expr->as.boolean.value ? 1.0 : 0.0;
        return 1;
    }
    if (expr->kind != EXPR_NUMBER) return 0;
    char *end;
    errno = 0;
    double number = strtod(expr->as.number.lexeme, &end);
    if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(number)) return 0;
    *value = number;
    return 1;
}
static int expr_equal(const Expr *a, const Expr *b){
    if (a == b) return 1;
    if (!a || !b || a->kind != b->kind) return 0;
    switch (a->kind){
    case EXPR_BOOL:
        return a->as.boolean.value == b->as.boolean.value;
    case EXPR_NUMBER:
        return strcmp(a->as.number.lexeme, b->as.number.lexeme) == 0;
    case EXPR_SYMBOL:
        return strcmp(a->as.symbol.name, b->as.symbol.name) == 0;
    case EXPR_UNARY:
        return a->as.unary.op == b->as.unary.op && expr_equal(a->as.unary.operand, b->as.unary.operand);
    case EXPR_BINARY:
        return a->as.binary.op == b->as.binary.op && expr_equal(a->as.binary.left, b->as.binary.left) && expr_equal(a->as.binary.right, b->as.binary.right);
    case EXPR_CALL:
        if (strcmp(a->as.call.name, b->as.call.name) != 0 || a->as.call.argument_count != b->as.call.argument_count) return 0;
        for (size_t i = 0; i < a->as.call.argument_count; i++){
            if (!expr_equal(a->as.call.arguments[i], b->as.call.arguments[i])) return 0;
        }
        return 1;
    }
    return 0;
}
static Expr *simplify_node(const Expr *expr);
static Expr *simplify_unary(const Expr *expr){
    Expr *operand = simplify_node(expr->as.unary.operand);
    if (!operand) return NULL;
    if (expr->as.unary.op == UNARY_POSITIVE) return operand;
    if (expr->as.unary.op == UNARY_NOT){
        double value;
        if (number_value(operand, &value)){
            expr_free(operand);
            return make_number(value == 0.0 ? 1.0 : 0.0);
        }
    }
    if (expr->as.unary.op == UNARY_NEGATIVE){
        double value;
        if (number_value(operand, &value)){
            expr_free(operand);
            return make_number(-value);
        }
        if (operand->kind == EXPR_UNARY && operand->as.unary.op == UNARY_NEGATIVE){
            Expr *result = operand->as.unary.operand;
            operand->as.unary.operand = NULL;
            expr_free(operand);
            return result;
        }
    }
    Expr *result = expr_unary(expr->as.unary.op, operand);
    if (!result) expr_free(operand);
    return result;
}
static int fold_binary(BinaryOp op, double left, double right, double *result){
    errno = 0;
    switch (op){
    case BINARY_ADD: *result = left + right; break;
    case BINARY_SUB: *result = left - right; break;
    case BINARY_MUL: *result = left * right; break;
    case BINARY_DIV:
        if (right == 0.0) return 0;
        *result = left / right;
        break;
    case BINARY_POW: *result = pow(left, right); break;
    case BINARY_AND: *result = left != 0.0 && right != 0.0 ? 1.0 : 0.0; break;
    case BINARY_OR: *result = left != 0.0 || right != 0.0 ? 1.0 : 0.0; break;
    default: return 0;
    }
    return errno != EDOM && errno != ERANGE && isfinite(*result);
}
static Expr *simplify_binary(const Expr *expr){
    Expr *left = simplify_node(expr->as.binary.left);
    if (!left) return NULL;
    Expr *right = simplify_node(expr->as.binary.right);
    if (!right){
        expr_free(left);
        return NULL;
    }
    BinaryOp op = expr->as.binary.op;
    double a, b, value;
    int left_is_number = number_value(left, &a);
    int right_is_number = number_value(right, &b);
    if (left_is_number && right_is_number && !(op == BINARY_POW && a == 0.0 && b == 0.0) && fold_binary(op, a, b, &value)){
        expr_free(left);
        expr_free(right);
        return make_number(value);
    }
    if (op == BINARY_SUB && expr_equal(left, right)){
        expr_free(left);
        expr_free(right);
        return make_number(0.0);
    }
    if (op == BINARY_ADD && expr_equal(left, right)){
        Expr *two = make_number(2.0);
        if (!two){
            expr_free(left);
            expr_free(right);
            return NULL;
        }
        expr_free(right);
        Expr *result = expr_binary(BINARY_MUL, two, left);
        if (!result){
            expr_free(two);
            expr_free(left);
        }
        return result;
    }
    if (op == BINARY_ADD){
        if (right_is_number && b == 0.0){
            expr_free(right);
            return left;
        }
        if (left_is_number && a == 0.0){
            expr_free(left);
            return right;
        }
    }
    if (op == BINARY_SUB && right_is_number && b == 0.0){
        expr_free(right);
        return left;
    }
    if (op == BINARY_MUL){
        if ((left_is_number && a == 0.0) || (right_is_number && b == 0.0)){
            expr_free(left);
            expr_free(right);
            return make_number(0.0);
        }
        if (right_is_number && b == 1.0){
            expr_free(right);
            return left;
        }
        if (left_is_number && a == 1.0){
            expr_free(left);
            return right;
        }
    }
    if (op == BINARY_DIV && right_is_number && b == 1.0){
        expr_free(right);
        return left;
    }
    if (op == BINARY_POW){
        if (right_is_number && b == 1.0){
            expr_free(right);
            return left;
        }
        if (right_is_number && b == 0.0 && !(left_is_number && a == 0.0)){
            expr_free(left);
            expr_free(right);
            return make_number(1.0);
        }
    }
    Expr *result = expr_binary(op, left, right);
    if (!result){
        expr_free(left);
        expr_free(right);
    }
    return result;
}
static Expr *simplify_call(const Expr *expr){
    size_t count = expr->as.call.argument_count;
    Expr **arguments = NULL;
    if (count){
        arguments = calloc(count, sizeof(*arguments));
        if (!arguments) return NULL;
    }
    for (size_t i = 0; i < count; i++){
        arguments[i] = simplify_node(expr->as.call.arguments[i]);
        if (!arguments[i]){
            for (size_t j = 0; j < i; j++) expr_free(arguments[j]);
            free(arguments);
            return NULL;
        }
    }
    Expr *result = expr_call(expr->as.call.name, strlen(expr->as.call.name), arguments, count);
    if (!result){
        for (size_t i = 0; i < count; i++) expr_free(arguments[i]);
        free(arguments);
    }
    return result;
}
static Expr *simplify_node(const Expr *expr){
    if (!expr) return NULL;
    switch (expr->kind){
    case EXPR_NULL:
        return expr_null();
    case EXPR_BOOL:
        return expr_bool(expr->as.boolean.value);
    case EXPR_NUMBER:
        return expr_number(expr->as.number.lexeme, strlen(expr->as.number.lexeme));
    case EXPR_SYMBOL:
        return expr_symbol(expr->as.symbol.name, strlen(expr->as.symbol.name));
    case EXPR_UNARY:
        return simplify_unary(expr);
    case EXPR_BINARY:
        return simplify_binary(expr);
    case EXPR_CALL:
        return simplify_call(expr);
    }
    return NULL;
}
Expr *expr_simplify(const Expr *expr){
    return simplify_node(expr);
}
