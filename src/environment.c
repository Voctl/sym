/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "environment.h"
static char *copy_string(const char *str){
    size_t length = strlen(str);
    char *copy = malloc(length + 1);
    if (!copy)
        return NULL;
    memcpy(copy, str, length + 1);
    return copy;
}
static Expr *clone_expr(const Expr *expr){
    if (!expr)
        return NULL;
    Expr *copy = NULL;
    switch (expr->kind){
    case EXPR_NUMBER:
        copy = expr_number(expr->as.number.lexeme, strlen(expr->as.number.lexeme));
        break;
    case EXPR_SYMBOL:
        copy = expr_symbol(expr->as.symbol.name, strlen(expr->as.symbol.name));
        break;
    case EXPR_UNARY: {
        Expr *operand = clone_expr(expr->as.unary.operand);
        if (!operand)
            return NULL;
        copy = expr_unary(expr->as.unary.op, operand);
        if (!copy)
            expr_free(operand);
        break;
    }
    case EXPR_BINARY: {
        Expr *left = clone_expr(expr->as.binary.left);
        if (!left)
            return NULL;
        Expr *right = clone_expr(expr->as.binary.right);
        if (!right){
            expr_free(left);
            return NULL;
        }
        copy = expr_binary(expr->as.binary.op, left, right);
        if (!copy){
            expr_free(left);
            expr_free(right);
        }
        break;
    }
    case EXPR_CALL: {
        size_t count = expr->as.call.argument_count;
        Expr **arguments = NULL;
        if (count){
            if (count > SIZE_MAX / sizeof(*arguments))
                return NULL;
            arguments = calloc(count, sizeof(*arguments));
            if (!arguments)
                return NULL;
        }
        for (size_t i = 0; i < count; i++){
            arguments[i] = clone_expr(expr->as.call.arguments[i]);
            if (!arguments[i]){
                for (size_t j = 0; j < i; j++)
                    expr_free(arguments[j]);
                free(arguments);
                return NULL;
            }
        }
        copy = expr_call(expr->as.call.name, strlen(expr->as.call.name), arguments, count);
        if (!copy){
            for (size_t i = 0; i < count; i++)
                expr_free(arguments[i]);
            free(arguments);
        }
        break;
    }
    }
    if (copy){
        copy->line = expr->line;
        copy->column = expr->column;
    }
    return copy;
}
static void function_entry_free(FunctionEntry *function){
    free(function->name);
    for (size_t i = 0; i < function->parameter_count; i++)
        free(function->parameters[i]);
    free(function->parameters);
    expr_free(function->body);
    memset(function, 0, sizeof(*function));
}
void environment_init(Environment *env){
    env->entries = NULL;
    env->count = 0;
    env->capacity = 0;
    env->functions = NULL;
    env->function_count = 0;
    env->function_capacity = 0;
    env->parent = NULL;
}
void environment_init_scope(Environment *env, const Environment *parent){
    environment_init(env);
    env->parent = parent;
}
void environment_free(Environment *env){
    if (!env)
        return;
    for (size_t i = 0; i < env->count; i++)
        free(env->entries[i].name);
    free(env->entries);
    for (size_t i = 0; i < env->function_count; i++)
        function_entry_free(&env->functions[i]);
    free(env->functions);
    environment_init(env);
}
int environment_set(Environment *env, const char *name, double value){
    if (!env || !name)
        return 0;
    for (size_t i = 0; i < env->count; i++){
        if (strcmp(env->entries[i].name, name) == 0){
            env->entries[i].value = value;
            return 1;
        }
    }
    char *copy = copy_string(name);
    if (!copy)
        return 0;
    if (env->count == env->capacity){
        size_t capacity = env->capacity ? env->capacity * 2 : 8;
        if (capacity < env->capacity || capacity > SIZE_MAX / sizeof(*env->entries)){
            free(copy);
            return 0;
        }
        EnvEntry *entries = realloc(env->entries, capacity * sizeof(*entries));
        if (!entries){
            free(copy);
            return 0;
        }
        env->entries = entries;
        env->capacity = capacity;
    }
    env->entries[env->count].name = copy;
    env->entries[env->count].value = value;
    env->count++;
    return 1;
}
int environment_assign(Environment *env, const char *name, double value){
    if (!env || !name)
        return 0;
    for (Environment *scope = env; scope; scope = (Environment *)scope->parent){
        for (size_t i = 0; i < scope->count; i++){
            if (strcmp(scope->entries[i].name, name) == 0){
                scope->entries[i].value = value;
                return 1;
            }
        }
    }
    return 0;
}
int environment_get(const Environment *env, const char *name, double *value){
    if (!env || !name || !value)
        return 0;
    for (const Environment *scope = env; scope; scope = scope->parent){
        for (size_t i = 0; i < scope->count; i++){
            if (strcmp(scope->entries[i].name, name) == 0){
                *value = scope->entries[i].value;
                return 1;
            }
        }
    }
    return 0;
}
int environment_set_function(Environment *env, const char *name, char *const *parameters, size_t parameter_count, const Expr *body){
    if (!env || !name || !body || (parameter_count && !parameters))
        return 0;
    FunctionEntry function = {0};
    function.name = copy_string(name);
    if (!function.name)
        return 0;
    if (parameter_count){
        if (parameter_count > SIZE_MAX / sizeof(*function.parameters))
            goto fail;
        function.parameters = calloc(parameter_count, sizeof(*function.parameters));
        if (!function.parameters)
            goto fail;
    }
    for (size_t i = 0; i < parameter_count; i++){
        function.parameters[i] = copy_string(parameters[i]);
        if (!function.parameters[i])
            goto fail;
        function.parameter_count++;
    }
    function.body = clone_expr(body);
    if (!function.body)
        goto fail;
    function.closure = env;
    for (size_t i = 0; i < env->function_count; i++){
        if (strcmp(env->functions[i].name, name) == 0){
            function_entry_free(&env->functions[i]);
            env->functions[i] = function;
            return 1;
        }
    }
    if (env->function_count == env->function_capacity){
        size_t capacity = env->function_capacity ? env->function_capacity * 2 : 8;
        if (capacity < env->function_capacity || capacity > SIZE_MAX / sizeof(*env->functions))
            goto fail;
        FunctionEntry *items = realloc(env->functions, capacity * sizeof(*items));
        if (!items)
            goto fail;
        env->functions = items;
        env->function_capacity = capacity;
    }
    env->functions[env->function_count++] = function;
    return 1;
fail:
    function_entry_free(&function);
    return 0;
}
const FunctionEntry *environment_get_function(const Environment *env, const char *name){
    if (!env || !name)
        return NULL;
    for (const Environment *scope = env; scope; scope = scope->parent){
        for (size_t i = 0; i < scope->function_count; i++){
            if (strcmp(scope->functions[i].name, name) == 0)
                return &scope->functions[i];
        }
    }
    return NULL;
}
