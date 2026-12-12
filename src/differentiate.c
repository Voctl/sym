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
#include "simplify.h"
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
static Expr *clone_expr(const Expr *expr, DiffStatus *status, unsigned depth){
    if (depth > MAX_DIFF_DEPTH){
        *status = DIFF_INVALID_EXPRESSION;
        return NULL;
    }
    if (!expr){
        *status = DIFF_INVALID_EXPRESSION;
        return NULL;
    }
    Expr *result = NULL;
    switch (expr->kind){
    case EXPR_NULL:
        result = expr_null();
        break;
    case EXPR_INDEX: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_ARRAY_INIT: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_FIELD: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_CHAR: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_STRING: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_VARIANT_CTOR: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_MATCH: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_TRY: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_STRUCT_INIT: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_SIZEOF: result = NULL; *status = DIFF_INVALID_EXPRESSION; return NULL;
    case EXPR_BOOL:
        result = expr_bool(expr->as.boolean.value);
        break;
    case EXPR_NUMBER:
        result = expr_number(expr->as.number.lexeme, strlen(expr->as.number.lexeme));
        break;
    case EXPR_SYMBOL:
        result = expr_symbol(expr->as.symbol.name, strlen(expr->as.symbol.name));
        break;
    case EXPR_UNARY: {
        Expr *operand = clone_expr(expr->as.unary.operand, status, depth + 1);
        if (!operand)
            return NULL;
        result = expr_unary(expr->as.unary.op, operand);
        if (!result)
            expr_free(operand);
        break;
    }
    case EXPR_BINARY: {
        Expr *left = clone_expr(expr->as.binary.left, status, depth + 1);
        if (!left)
            return NULL;
        Expr *right = clone_expr(expr->as.binary.right, status, depth + 1);
        if (!right){
            expr_free(left);
            return NULL;
        }
        result = expr_binary(expr->as.binary.op, left, right);
        if (!result){
            expr_free(left);
            expr_free(right);
        }
        break;
    }
    case EXPR_CALL: {
        size_t count = expr->as.call.argument_count;
        Expr **arguments = NULL;
        if (count){
            arguments = calloc(count, sizeof(*arguments));
            if (!arguments){
                *status = DIFF_OUT_OF_MEMORY;
                return NULL;
            }
        }
        size_t done = 0;
        while (done < count){
            arguments[done] = clone_expr(expr->as.call.arguments[done], status, depth + 1);
            if (!arguments[done])
                break;
            done++;
        }
        if (done < count){
            for (size_t i = 0; i < done; i++)
                expr_free(arguments[i]);
            free(arguments);
            return NULL;
        }
        result = expr_call(expr->as.call.name, strlen(expr->as.call.name), arguments, count);
        if (!result){
            for (size_t i = 0; i < count; i++)
                expr_free(arguments[i]);
            free(arguments);
        }
        break;
    }
    }
    if (!result && *status == DIFF_OK)
        *status = DIFF_OUT_OF_MEMORY;
    return result;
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
static int depends_on(const Expr *expr, const char *variable, unsigned depth){
    if (depth > MAX_DIFF_DEPTH)
        return 0;
    if (!expr)
        return 0;
    switch (expr->kind){
    case EXPR_NULL:
    case EXPR_BOOL:
    case EXPR_NUMBER:
        return 0;
    case EXPR_INDEX:
        return depends_on(expr->as.index.base, variable, depth + 1) || depends_on(expr->as.index.index, variable, depth + 1);
    case EXPR_FIELD:
        return depends_on(expr->as.field.base, variable, depth + 1);
    case EXPR_STRUCT_INIT: {
        for (size_t i = 0; i < expr->as.struct_init.field_count; i++){
            if (depends_on(expr->as.struct_init.values[i], variable, depth + 1))
                return 1;
        }
        return 0;
    }
    case EXPR_SIZEOF:
        return 0;
    case EXPR_ARRAY_INIT: {
        for (size_t i = 0; i < expr->as.array_init.element_count; i++){
            if (depends_on(expr->as.array_init.elements[i], variable, depth + 1))
                return 1;
        }
        return 0;
    }
    case EXPR_SYMBOL:
        return strcmp(expr->as.symbol.name, variable) == 0;
    case EXPR_UNARY:
        return depends_on(expr->as.unary.operand, variable, depth + 1);
    case EXPR_BINARY:
        return depends_on(expr->as.binary.left, variable, depth + 1) || depends_on(expr->as.binary.right, variable, depth + 1);
    case EXPR_CALL:
        for (size_t i = 0; i < expr->as.call.argument_count; i++){
            if (depends_on(expr->as.call.arguments[i], variable, depth + 1))
                return 1;
        }
        return 0;
    }
    return 0;
}
static Expr *make_call1(const char *name, Expr *argument, DiffStatus *status){
    if (!argument){
        if (*status == DIFF_OK)
            *status = DIFF_OUT_OF_MEMORY;
        return NULL;
    }
    Expr **arguments = calloc(1, sizeof(*arguments));
    if (!arguments){
        expr_free(argument);
        *status = DIFF_OUT_OF_MEMORY;
        return NULL;
    }
    arguments[0] = argument;
    Expr *result = expr_call(name, strlen(name), arguments, 1);
    if (!result){
        free(arguments);
        expr_free(argument);
        *status = DIFF_OUT_OF_MEMORY;
        return NULL;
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
    case EXPR_NULL:
    case EXPR_BOOL: {
        Expr *result = make_number(0.0);
        if (!result) *status = DIFF_OUT_OF_MEMORY;
        return result;
    }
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
        BinaryOp op = expr->as.binary.op;
        if (op != BINARY_ADD && op != BINARY_SUB && op != BINARY_MUL && op != BINARY_DIV && op != BINARY_POW){
            *status = DIFF_UNSUPPORTED_EXPRESSION;
            return NULL;
        }
        if (op == BINARY_POW){
            if (depends_on(expr->as.binary.right, variable, depth + 1)){
                *status = DIFF_UNSUPPORTED_EXPRESSION;
                return NULL;
            }
            Expr *base_diff = diff_node(expr->as.binary.left, variable, depth + 1, status);
            if (!base_diff)
                return NULL;
            Expr *one = make_number(1.0);
            Expr *reduced = make_binary(BINARY_SUB, clone_expr(expr->as.binary.right, status, depth + 1), one, status);
            if (!reduced){
                expr_free(base_diff);
                return NULL;
            }
            Expr *power = make_binary(BINARY_POW, clone_expr(expr->as.binary.left, status, depth + 1), reduced, status);
            if (!power){
                expr_free(base_diff);
                return NULL;
            }
            Expr *coefficient = clone_expr(expr->as.binary.right, status, depth + 1);
            if (!coefficient){
                expr_free(power);
                expr_free(base_diff);
                return NULL;
            }
            Expr *term = make_binary(BINARY_MUL, coefficient, power, status);
            if (!term){
                expr_free(base_diff);
                return NULL;
            }
            return make_binary(BINARY_MUL, term, base_diff, status);
        }
        Expr *left = diff_node(expr->as.binary.left, variable, depth + 1, status);
        if (!left)
            return NULL;
        Expr *right = diff_node(expr->as.binary.right, variable, depth + 1, status);
        if (!right){
            expr_free(left);
            return NULL;
        }
        if (op == BINARY_ADD || op == BINARY_SUB)
            return make_binary(op, left, right, status);
        if (op == BINARY_DIV){
            Expr *first = make_binary(BINARY_MUL, left, clone_expr(expr->as.binary.right, status, depth + 1), status);
            if (!first){
                expr_free(right);
                return NULL;
            }
            Expr *second = make_binary(BINARY_MUL, clone_expr(expr->as.binary.left, status, depth + 1), right, status);
            if (!second){
                expr_free(first);
                return NULL;
            }
            Expr *numerator = make_binary(BINARY_SUB, first, second, status);
            if (!numerator)
                return NULL;
            Expr *two = make_number(2.0);
            if (!two){
                expr_free(numerator);
                *status = DIFF_OUT_OF_MEMORY;
                return NULL;
            }
            Expr *denominator = make_binary(BINARY_POW, clone_expr(expr->as.binary.right, status, depth + 1), two, status);
            if (!denominator){
                expr_free(numerator);
                return NULL;
            }
            return make_binary(BINARY_DIV, numerator, denominator, status);
        }
        Expr *right_clone = clone_expr(expr->as.binary.right, status, depth + 1);
        Expr *first = make_binary(BINARY_MUL, left, right_clone, status);
        if (!first){
            expr_free(right);
            return NULL;
        }
        Expr *left_clone = clone_expr(expr->as.binary.left, status, depth + 1);
        Expr *second = make_binary(BINARY_MUL, left_clone, right, status);
        if (!second){
            expr_free(first);
            return NULL;
        }
        return make_binary(BINARY_ADD, first, second, status);
    }
    case EXPR_CALL: {
        int is_sin = strcmp(expr->as.call.name, "sin") == 0;
        int is_cos = strcmp(expr->as.call.name, "cos") == 0;
        int is_tan = strcmp(expr->as.call.name, "tan") == 0;
        int is_sqrt = strcmp(expr->as.call.name, "sqrt") == 0;
        int is_log = strcmp(expr->as.call.name, "log") == 0;
        int is_log10 = strcmp(expr->as.call.name, "log10") == 0;
        int is_exp = strcmp(expr->as.call.name, "exp") == 0;
        if (expr->as.call.argument_count != 1 || (!is_sin && !is_cos && !is_tan && !is_sqrt && !is_log && !is_log10 && !is_exp)){
            *status = DIFF_UNSUPPORTED_EXPRESSION;
            return NULL;
        }
        Expr *argument_diff = diff_node(expr->as.call.arguments[0], variable, depth + 1, status);
        if (!argument_diff)
            return NULL;
        if (is_sin){
            Expr *cosine = make_call1("cos", clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
            if (!cosine){
                expr_free(argument_diff);
                return NULL;
            }
            return make_binary(BINARY_MUL, cosine, argument_diff, status);
        }
        if (is_tan){
            Expr *cosine = make_call1("cos", clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
            if (!cosine){
                expr_free(argument_diff);
                return NULL;
            }
            Expr *denominator = make_binary(BINARY_POW, cosine, make_number(2.0), status);
            if (!denominator){
                expr_free(argument_diff);
                return NULL;
            }
            return make_binary(BINARY_DIV, argument_diff, denominator, status);
        }
        if (is_sqrt){
            Expr *root = make_call1("sqrt", clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
            if (!root){
                expr_free(argument_diff);
                return NULL;
            }
            Expr *denominator = make_binary(BINARY_MUL, make_number(2.0), root, status);
            if (!denominator){
                expr_free(argument_diff);
                return NULL;
            }
            return make_binary(BINARY_DIV, argument_diff, denominator, status);
        }
        if (is_log)
            return make_binary(BINARY_DIV, argument_diff, clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
        if (is_log10){
            Expr *natural = make_call1("log", make_number(10.0), status);
            if (!natural){
                expr_free(argument_diff);
                return NULL;
            }
            Expr *denominator = make_binary(BINARY_MUL, clone_expr(expr->as.call.arguments[0], status, depth + 1), natural, status);
            if (!denominator){
                expr_free(argument_diff);
                return NULL;
            }
            return make_binary(BINARY_DIV, argument_diff, denominator, status);
        }
        if (is_exp){
            Expr *exponential = make_call1("exp", clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
            if (!exponential){
                expr_free(argument_diff);
                return NULL;
            }
            return make_binary(BINARY_MUL, exponential, argument_diff, status);
        }
        Expr *sine = make_call1("sin", clone_expr(expr->as.call.arguments[0], status, depth + 1), status);
        if (!sine){
            expr_free(argument_diff);
            return NULL;
        }
        Expr *negative_sine = expr_unary(UNARY_NEGATIVE, sine);
        if (!negative_sine){
            expr_free(sine);
            expr_free(argument_diff);
            *status = DIFF_OUT_OF_MEMORY;
            return NULL;
        }
        return make_binary(BINARY_MUL, negative_sine, argument_diff, status);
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
    Expr *simplified = expr_simplify(derivative);
    expr_free(derivative);
    if (!simplified)
        return DIFF_OUT_OF_MEMORY;
    *result = simplified;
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
