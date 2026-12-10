/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include "eval.h"
#include <stdio.h>
#include <stdint.h>

#define MAX_EVAL_DEPTH 256
#define MAX_STMT_DEPTH 256
#define MAX_LOOP_ITERATIONS 100000ul
static unsigned long loop_iterations;

typedef double (*MathFunction)(double);
static double builtin_identity(double value){
    return value;
}
static double builtin_trunc32(double value){
    uint32_t bits = (uint32_t)(int64_t)value;
    return bits <= 2147483647u ? (double)bits : (double)((int64_t)bits - 4294967296LL);
}
static double builtin_print(double value){
    printf("%.17g\n", value);
    fflush(stdout);
    return value;
}
static int read_input_double(double *result){
    char buffer[256];
    if (!fgets(buffer, sizeof(buffer), stdin))
        return 0;
    char *end = NULL;
    double value = strtod(buffer, &end);
    if (end == buffer)
        return 0;
    *result = value;
    return 1;
}

typedef struct {
    const char *name;
    MathFunction function;
} BuiltinFunction;

static const BuiltinFunction builtins[] = {
    {"sin", sin},
    {"cos", cos},
    {"tan", tan},
    {"asin", asin},
    {"acos", acos},
    {"atan", atan},
    {"sqrt", sqrt},
    {"abs", fabs},
    {"log", log},
    {"log10", log10},
    {"log2", log2},
    {"exp", exp},
    {"floor", floor},
    {"ceil", ceil},
    {"round", round},
    {"print", builtin_print},
    {"to_i64", trunc},
    {"to_f64", builtin_identity},
    {"to_i32", builtin_trunc32}
};

int eval_is_builtin_function(const char *name){
    if (!name || !name[0])
        return 0;
    if (strcmp(name, "pow") == 0 || strcmp(name, "input") == 0)
        return 1;
    for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++){
        if (strcmp(name, builtins[i].name) == 0)
            return 1;
    }
    return 0;
}
static EvalStatus eval_node(const Expr *expr, const Environment *env, double *result, unsigned depth);
static EvalStatus eval_statement_node(const Stmt *stmt, Environment *env, double *result, unsigned depth);

static int expr_is_int_literal_like(const Expr *expr){
    if (!expr)
        return 0;
    switch (expr->kind){
    case EXPR_NUMBER:
        return expr->as.number.lexeme && !strchr(expr->as.number.lexeme, '.') &&
               !strchr(expr->as.number.lexeme, 'e') && !strchr(expr->as.number.lexeme, 'E');
    case EXPR_UNARY:
        return expr->as.unary.op == UNARY_NEGATIVE && expr_is_int_literal_like(expr->as.unary.operand);
    case EXPR_BINARY:
        if (expr->as.binary.op == BINARY_ADD || expr->as.binary.op == BINARY_SUB ||
            expr->as.binary.op == BINARY_MUL || expr->as.binary.op == BINARY_DIV ||
            expr->as.binary.op == BINARY_MOD)
            return expr_is_int_literal_like(expr->as.binary.left) && expr_is_int_literal_like(expr->as.binary.right);
        return 0;
    default:
        return 0;
    }
}
static int expr_is_typed_int(const Expr *expr, const Environment *env){
    if (!expr)
        return 0;
    switch (expr->kind){
    case EXPR_SYMBOL:
        return environment_is_int_var(env, expr->as.symbol.name) == 1;
    case EXPR_UNARY:
        return expr->as.unary.op == UNARY_NEGATIVE && expr_is_typed_int(expr->as.unary.operand, env);
    case EXPR_BINARY:
        if (expr->as.binary.op == BINARY_ADD || expr->as.binary.op == BINARY_SUB ||
            expr->as.binary.op == BINARY_MUL || expr->as.binary.op == BINARY_DIV ||
            expr->as.binary.op == BINARY_MOD)
            return expr_is_typed_int(expr->as.binary.left, env) && expr_is_typed_int(expr->as.binary.right, env);
        return 0;
    case EXPR_CALL: {
        if (strcmp(expr->as.call.name, "to_i64") == 0)
            return 1;
        const FunctionEntry *function = environment_get_function(env, expr->as.call.name);
        return function && function->return_type == SYM_TYPE_I64;
    }
    default:
        return 0;
    }
}
static int int_mode_for_binary(const Expr *expr, const Environment *env){
    int left_typed = expr_is_typed_int(expr->as.binary.left, env);
    int right_typed = expr_is_typed_int(expr->as.binary.right, env);
    if (!left_typed && !right_typed)
        return 0;
    int left_ok = left_typed || expr_is_int_literal_like(expr->as.binary.left);
    int right_ok = right_typed || expr_is_int_literal_like(expr->as.binary.right);
    return left_ok && right_ok;
}
static EvalStatus eval_call(const Expr *expr, const Environment *env, double *result, unsigned depth){
    const char *name = expr->as.call.name;
    size_t count = expr->as.call.argument_count;
    if (strcmp(name, "input") == 0){
        if (count != 0)
            return EVAL_ARGUMENT_COUNT;
        double value = 0.0;
        if (!read_input_double(&value))
            return EVAL_INVALID_NUMBER;
        if (!isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    if (strcmp(name, "pow") == 0){
        if (count != 2)
            return EVAL_ARGUMENT_COUNT;
        double a, b;
        EvalStatus status = eval_node(expr->as.call.arguments[0], env, &a, depth + 1);
        if (status != EVAL_OK)
            return status;
        status = eval_node(expr->as.call.arguments[1], env, &b, depth + 1);
        if (status != EVAL_OK)
            return status;
        errno = 0;
        double value = pow(a, b);
        if (errno == EDOM || errno == ERANGE || !isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++){
        if (strcmp(name, builtins[i].name) == 0){
            if (count != 1)
                return EVAL_ARGUMENT_COUNT;
            double argument;
            EvalStatus status = eval_node(expr->as.call.arguments[0], env, &argument, depth + 1);
            if (status != EVAL_OK)
                return status;
            errno = 0;
            double value = builtins[i].function(argument);
            if (errno == EDOM || errno == ERANGE || !isfinite(value))
                return EVAL_MATH_ERROR;
            *result = value;
            return EVAL_OK;
        }
    }
    const FunctionEntry *function = environment_get_function(env, name);
    if (!function)
        return EVAL_UNKNOWN_FUNCTION;
    if (count != function->parameter_count)
        return EVAL_ARGUMENT_COUNT;
    Environment local;
    environment_init_scope(&local, function->closure);
    for (size_t i = 0; i < count; i++){
        double argument;
        EvalStatus status = eval_node(expr->as.call.arguments[i], env, &argument, depth + 1);
        if (status != EVAL_OK){
            environment_free(&local);
            return status;
        }
        int param_is_int = function->parameter_types &&
            function->parameter_types[i] == SYM_TYPE_I64;
        int param_is_bool = function->parameter_types &&
            function->parameter_types[i] == SYM_TYPE_BOOL;
        int stored = param_is_bool
            ? environment_set_bool(&local, function->parameters[i], argument != 0.0)
            : param_is_int
            ? environment_set_int(&local, function->parameters[i], (int64_t)argument)
            : environment_set(&local, function->parameters[i], argument);
        if (!stored){
            environment_free(&local);
            return EVAL_OUT_OF_MEMORY;
        }
    }
    EvalStatus status = eval_statement_node(function->body, &local, result, depth);
    environment_free(&local);
    if (status == EVAL_RETURN){
        if (function->return_type == SYM_TYPE_I64)
            *result = (double)(int64_t)*result;
        else if (function->return_type == SYM_TYPE_BOOL)
            *result = *result != 0.0 ? 1.0 : 0.0;
        return EVAL_OK;
    }
    return status;
}

static EvalStatus eval_node(const Expr *expr, const Environment *env, double *result, unsigned depth){
    if (!expr)
        return EVAL_INVALID_EXPRESSION;
    if (depth > MAX_EVAL_DEPTH)
        return EVAL_RECURSION_LIMIT;
    switch (expr->kind){
    case EXPR_NUMBER: {
        char *end;
        errno = 0;
        double value = strtod(expr->as.number.lexeme, &end);
        if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(value))
            return EVAL_INVALID_NUMBER;
        *result = value;
        return EVAL_OK;
    }
    case EXPR_BOOL:
        *result = expr->as.boolean.value ? 1.0 : 0.0;
        return EVAL_OK;
    case EXPR_SYMBOL:
        if (!environment_get(env, expr->as.symbol.name, result))
            return EVAL_UNDEFINED_SYMBOL;
        return EVAL_OK;
    case EXPR_UNARY: {
        double value;
        EvalStatus status = eval_node(expr->as.unary.operand, env, &value, depth + 1);
        if (status != EVAL_OK)
            return status;
        if (expr->as.unary.op == UNARY_NEGATIVE && expr_is_typed_int(expr->as.unary.operand, env)){
            int64_t operand = (int64_t)value;
            *result = (double)(int64_t)(0ULL - (uint64_t)operand);
            return EVAL_OK;
        }
        if (expr->as.unary.op == UNARY_NEGATIVE)
            value = -value;
        else if (expr->as.unary.op == UNARY_NOT)
            value = value == 0.0 ? 1.0 : 0.0;
        if (!isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    case EXPR_BINARY: {
        double left, right;
        EvalStatus status = eval_node(expr->as.binary.left, env, &left, depth + 1);
        if (status != EVAL_OK)
            return status;
        if (expr->as.binary.op == BINARY_AND && left == 0.0){
            *result = 0.0;
            return EVAL_OK;
        }
        if (expr->as.binary.op == BINARY_OR && left != 0.0){
            *result = 1.0;
            return EVAL_OK;
        }
        status = eval_node(expr->as.binary.right, env, &right, depth + 1);
        if (status != EVAL_OK)
            return status;
        if (int_mode_for_binary(expr, env) &&
            expr->as.binary.op != BINARY_AND && expr->as.binary.op != BINARY_OR &&
            expr->as.binary.op != BINARY_POW){
            int64_t ileft = (int64_t)left;
            int64_t iright = (int64_t)right;
            int64_t ivalue = 0;
            switch (expr->as.binary.op){
            case BINARY_ADD: ivalue = (int64_t)((uint64_t)ileft + (uint64_t)iright); break;
            case BINARY_SUB: ivalue = (int64_t)((uint64_t)ileft - (uint64_t)iright); break;
            case BINARY_MUL: ivalue = (int64_t)((uint64_t)ileft * (uint64_t)iright); break;
            case BINARY_DIV:
                if (iright == 0)
                    return EVAL_DIVISION_BY_ZERO;
                if (ileft == INT64_MIN && iright == -1)
                    return EVAL_MATH_ERROR;
                ivalue = ileft / iright;
                break;
            case BINARY_MOD:
                if (iright == 0)
                    return EVAL_DIVISION_BY_ZERO;
                ivalue = iright == -1 ? 0 : ileft % iright;
                break;
            case BINARY_EQ: ivalue = ileft == iright ? 1 : 0; break;
            case BINARY_NE: ivalue = ileft != iright ? 1 : 0; break;
            case BINARY_LT: ivalue = ileft < iright ? 1 : 0; break;
            case BINARY_LE: ivalue = ileft <= iright ? 1 : 0; break;
            case BINARY_GT: ivalue = ileft > iright ? 1 : 0; break;
            case BINARY_GE: ivalue = ileft >= iright ? 1 : 0; break;
            default: return EVAL_INVALID_EXPRESSION;
            }
            *result = (double)ivalue;
            return EVAL_OK;
        }
        double value;
        switch (expr->as.binary.op){
        case BINARY_ADD:
            value = left + right;
            break;
        case BINARY_SUB:
            value = left - right;
            break;
        case BINARY_MUL:
            value = left * right;
            break;
        case BINARY_DIV:
            if (right == 0.0)
                return EVAL_DIVISION_BY_ZERO;
            value = left / right;
            break;
        case BINARY_MOD:
            return EVAL_INVALID_EXPRESSION;
        case BINARY_POW:
            errno = 0;
            value = pow(left, right);
            if (errno == EDOM || errno == ERANGE)
                return EVAL_MATH_ERROR;
            break;
        case BINARY_EQ:
            value = left == right ? 1.0 : 0.0;
            break;
        case BINARY_NE:
            value = left != right ? 1.0 : 0.0;
            break;
        case BINARY_LT:
            value = left < right ? 1.0 : 0.0;
            break;
        case BINARY_LE:
            value = left <= right ? 1.0 : 0.0;
            break;
        case BINARY_GT:
            value = left > right ? 1.0 : 0.0;
            break;
        case BINARY_GE:
            value = left >= right ? 1.0 : 0.0;
            break;
        case BINARY_AND:
            value = left != 0.0 && right != 0.0 ? 1.0 : 0.0;
            break;
        case BINARY_OR:
            value = left != 0.0 || right != 0.0 ? 1.0 : 0.0;
            break;
        default:
            return EVAL_INVALID_EXPRESSION;
        }
        if (!isfinite(value))
            return EVAL_MATH_ERROR;
        *result = value;
        return EVAL_OK;
    }
    case EXPR_CALL:
        return eval_call(expr, env, result, depth + 1);
    }
    return EVAL_INVALID_EXPRESSION;
}

EvalStatus eval_expression(const Expr *expr, const Environment *env, double *result){
    if (!result || !env)
        return EVAL_INVALID_EXPRESSION;
    return eval_node(expr, env, result, 0);
}

static EvalStatus eval_statement_node(const Stmt *stmt, Environment *env, double *result, unsigned depth);
EvalStatus eval_statement(const Stmt *stmt, Environment *env, double *result){
    loop_iterations = 0;
    return eval_statement_node(stmt, env, result, 0);
}
static EvalStatus eval_statement_node(const Stmt *stmt, Environment *env, double *result, unsigned depth){
    if (!stmt || !env || !result)
        return EVAL_INVALID_EXPRESSION;
    if (depth > MAX_STMT_DEPTH)
        return EVAL_RECURSION_LIMIT;
    switch (stmt->kind){
    case STMT_EXPRESSION:
        return eval_node(stmt->as.expression, env, result, depth);
    case STMT_LET: {
        double value;
        EvalStatus status = eval_node(stmt->as.let.initializer, env, &value, depth);
        if (status != EVAL_OK)
            return status;
        if (stmt->as.let.type == SYM_TYPE_I64){
            int64_t ivalue = (int64_t)value;
            if (!environment_set_int(env, stmt->as.let.name, ivalue))
                return EVAL_OUT_OF_MEMORY;
            *result = (double)ivalue;
            return EVAL_OK;
        }
        if (stmt->as.let.type == SYM_TYPE_BOOL){
            int bvalue = value != 0.0;
            if (!environment_set_bool(env, stmt->as.let.name, bvalue))
                return EVAL_OUT_OF_MEMORY;
            *result = bvalue ? 1.0 : 0.0;
            return EVAL_OK;
        }
        if (stmt->as.let.type != SYM_TYPE_INVALID && stmt->as.let.type != SYM_TYPE_F64)
            return EVAL_INVALID_EXPRESSION;
        if (!environment_set(env, stmt->as.let.name, value))
            return EVAL_OUT_OF_MEMORY;
        *result = value;
        return EVAL_OK;
    }
    case STMT_FUNCTION:
        if (!environment_set_function_typed(env, stmt->as.function.name, stmt->as.function.parameters, stmt->as.function.parameter_types, stmt->as.function.parameter_count, stmt->as.function.return_type, stmt->as.function.body))
            return EVAL_OUT_OF_MEMORY;
        *result = 0.0;
        return EVAL_OK;
    case STMT_BLOCK: {
        /* Child scope: let bindings stay in this scope and shadow outer names.
         * Direct function declarations are hoisted for the whole block:
         * they are registered, in order, before any statement executes. */
        Environment local;
        environment_init_scope(&local, env);
        double block_result = 0.0;
        double child_result = 0.0;
        EvalStatus status = EVAL_OK;
        for (size_t i = 0; i < stmt->as.block.statement_count; i++){
            const Stmt *child = stmt->as.block.statements[i];
            if (child && child->kind == STMT_FUNCTION){
                if (!environment_set_function_typed(&local, child->as.function.name, child->as.function.parameters, child->as.function.parameter_types, child->as.function.parameter_count, child->as.function.return_type, child->as.function.body)){
                    status = EVAL_OUT_OF_MEMORY;
                    break;
                }
            }
        }
        for (size_t i = 0; status == EVAL_OK && i < stmt->as.block.statement_count; i++){
            const Stmt *child = stmt->as.block.statements[i];
            if (child && child->kind == STMT_FUNCTION)
                continue;
            child_result = 0.0;
            status = eval_statement_node(child, &local, &child_result, depth + 1);
            if (status != EVAL_OK)
                break;
            if (child->kind == STMT_EXPRESSION || child->kind == STMT_BLOCK ||
                child->kind == STMT_IF || child->kind == STMT_ASSIGN || child->kind == STMT_WHILE)
                block_result = child_result;
        }
        environment_free(&local);
        if (status == EVAL_RETURN){
            *result = child_result;
            return status;
        }
        if (status != EVAL_OK)
            return status;
        *result = block_result;
        return EVAL_OK;
    }
    case STMT_ASSIGN: {
        double value;
        EvalStatus status = eval_node(stmt->as.assign.value, env, &value, depth);
        if (status != EVAL_OK)
            return status;
        if (environment_is_bool_var(env, stmt->as.assign.name) == 1){
            int bvalue = value != 0.0;
            if (!environment_assign_bool(env, stmt->as.assign.name, bvalue))
                return EVAL_UNDEFINED_SYMBOL;
            *result = bvalue ? 1.0 : 0.0;
            return EVAL_OK;
        }
        if (environment_is_int_var(env, stmt->as.assign.name) == 1){
            int64_t ivalue = (int64_t)value;
            if (!environment_assign_int(env, stmt->as.assign.name, ivalue))
                return EVAL_UNDEFINED_SYMBOL;
            *result = (double)ivalue;
            return EVAL_OK;
        }
        if (!environment_assign(env, stmt->as.assign.name, value))
            return EVAL_UNDEFINED_SYMBOL;
        *result = value;
        return EVAL_OK;
    }
    case STMT_IF: {
        double condition = 0.0;
        EvalStatus status = eval_node(stmt->as.if_statement.condition, env, &condition, depth);
        if (status != EVAL_OK)
            return status;
        if (condition != 0.0)
            return eval_statement_node(stmt->as.if_statement.then_branch, env, result, depth + 1);
        if (stmt->as.if_statement.else_branch)
            return eval_statement_node(stmt->as.if_statement.else_branch, env, result, depth + 1);
        *result = 0.0;
        return EVAL_OK;
    }
    case STMT_RETURN: {
        if (!stmt->as.return_statement.value){
            *result = 0.0;
            return EVAL_RETURN;
        }
        EvalStatus status = eval_node(stmt->as.return_statement.value, env, result, depth);
        if (status != EVAL_OK)
            return status;
        return EVAL_RETURN;
    }
    case STMT_WHILE: {
        double last = 0.0;
        for (;;){
            double condition = 0.0;
            EvalStatus status = eval_node(stmt->as.while_statement.condition, env, &condition, depth);
            if (status != EVAL_OK)
                return status;
            if (condition == 0.0)
                break;
            if (++loop_iterations > MAX_LOOP_ITERATIONS)
                return EVAL_LOOP_LIMIT;
            status = eval_statement_node(stmt->as.while_statement.body, env, &last, depth + 1);
            if (status == EVAL_RETURN){
                *result = last;
                return status;
            }
            if (status != EVAL_OK)
                return status;
        }
        *result = last;
        return EVAL_OK;
    }
    }
    return EVAL_INVALID_EXPRESSION;
}
