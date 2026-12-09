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
static void free_parameters(char **parameters, size_t count){
    if (!parameters)
        return;
    for (size_t i = 0; i < count; i++)
        free(parameters[i]);
    free(parameters);
}
static Stmt *clone_stmt(const Stmt *stmt){
    if (!stmt)
        return NULL;
    Stmt *copy = NULL;
    switch (stmt->kind){
    case STMT_EXPRESSION: {
        Expr *expression = clone_expr(stmt->as.expression);
        if (!expression)
            return NULL;
        copy = stmt_expression(expression);
        if (!copy)
            expr_free(expression);
        break;
    }
    case STMT_LET: {
        Expr *initializer = clone_expr(stmt->as.let.initializer);
        if (!initializer)
            return NULL;
        copy = stmt_let(stmt->as.let.name, strlen(stmt->as.let.name), initializer);
        if (!copy)
            expr_free(initializer);
        break;
    }
    case STMT_FUNCTION: {
        size_t count = stmt->as.function.parameter_count;
        char **parameters = NULL;
        if (count){
            if (count > SIZE_MAX / sizeof(*parameters))
                return NULL;
            parameters = calloc(count, sizeof(*parameters));
            if (!parameters)
                return NULL;
        }
        size_t done = 0;
        while (done < count){
            parameters[done] = copy_string(stmt->as.function.parameters[done]);
            if (!parameters[done])
                break;
            done++;
        }
        if (done < count){
            free_parameters(parameters, done);
            return NULL;
        }
        Stmt *body = clone_stmt(stmt->as.function.body);
        if (!body){
            free_parameters(parameters, count);
            return NULL;
        }
        copy = stmt_function(stmt->as.function.name, strlen(stmt->as.function.name), parameters, count, body);
        if (!copy){
            free_parameters(parameters, count);
            stmt_free(body);
        }
        break;
    }
    case STMT_BLOCK: {
        size_t count = stmt->as.block.statement_count;
        Stmt **statements = NULL;
        if (count){
            if (count > SIZE_MAX / sizeof(*statements))
                return NULL;
            statements = calloc(count, sizeof(*statements));
            if (!statements)
                return NULL;
        }
        size_t done = 0;
        while (done < count){
            statements[done] = clone_stmt(stmt->as.block.statements[done]);
            if (!statements[done])
                break;
            done++;
        }
        if (done < count){
            for (size_t i = 0; i < done; i++)
                stmt_free(statements[i]);
            free(statements);
            return NULL;
        }
        copy = stmt_block(statements, count);
        if (!copy){
            for (size_t i = 0; i < count; i++)
                stmt_free(statements[i]);
            free(statements);
        }
        break;
    }
    case STMT_IF: {
        Expr *condition = clone_expr(stmt->as.if_statement.condition);
        if (!condition)
            return NULL;
        Stmt *then_branch = clone_stmt(stmt->as.if_statement.then_branch);
        if (!then_branch){
            expr_free(condition);
            return NULL;
        }
        Stmt *else_branch = NULL;
        if (stmt->as.if_statement.else_branch)
            else_branch = clone_stmt(stmt->as.if_statement.else_branch);
        if (stmt->as.if_statement.else_branch && !else_branch){
            expr_free(condition);
            stmt_free(then_branch);
            return NULL;
        }
        copy = stmt_if(condition, then_branch, else_branch);
        if (!copy){
            expr_free(condition);
            stmt_free(then_branch);
            stmt_free(else_branch);
        }
        break;
    }
    case STMT_ASSIGN: {
        Expr *value = clone_expr(stmt->as.assign.value);
        if (!value)
            return NULL;
        copy = stmt_assign(stmt->as.assign.name, strlen(stmt->as.assign.name), value);
        if (!copy)
            expr_free(value);
        break;
    }
    case STMT_WHILE: {
        Expr *condition = clone_expr(stmt->as.while_statement.condition);
        if (!condition)
            return NULL;
        Stmt *body = clone_stmt(stmt->as.while_statement.body);
        if (!body){
            expr_free(condition);
            return NULL;
        }
        copy = stmt_while(condition, body);
        if (!copy){
            expr_free(condition);
            stmt_free(body);
        }
        break;
    }
    case STMT_RETURN: {
        Expr *value = NULL;
        if (stmt->as.return_statement.value){
            value = clone_expr(stmt->as.return_statement.value);
            if (!value)
                return NULL;
        }
        copy = stmt_return(value);
        if (!copy)
            expr_free(value);
        break;
    }
    }
    return copy;
}
static void function_entry_free(FunctionEntry *function){
    free(function->name);
    for (size_t i = 0; i < function->parameter_count; i++)
        free(function->parameters[i]);
    free(function->parameters);
    stmt_free(function->body);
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
int environment_set_function(Environment *env, const char *name, char *const *parameters, size_t parameter_count, const Stmt *body){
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
    function.body = clone_stmt(body);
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
