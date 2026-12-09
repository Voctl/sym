/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <string.h>
#include "semantic.h"
#include "eval.h"
static int scope_has_variable(const Environment *scope, const char *name){
    double value = 0.0;
    return environment_get(scope, name, &value);
}
static int scope_has_function(const Environment *scope, const char *name){
    if (eval_is_builtin_function(name))
        return 1;
    if (environment_get_function(scope, name))
        return 1;
    return scope_has_variable(scope, name);
}
static SemanticStatus declare_name(Environment *scope, const char *name){
    if (!name || !name[0])
        return SEMANTIC_INVALID_EXPRESSION;
    if (!environment_set(scope, name, 0.0))
        return SEMANTIC_OUT_OF_MEMORY;
    return SEMANTIC_OK;
}
static SemanticStatus analyze_expr(const Expr *expr, const Environment *scope);
static SemanticStatus analyze_stmt(const Stmt *stmt, Environment *scope, int in_function);
static SemanticStatus analyze_expr(const Expr *expr, const Environment *scope){
    if (!expr)
        return SEMANTIC_INVALID_EXPRESSION;
    switch (expr->kind){
    case EXPR_NUMBER:
        return SEMANTIC_OK;
    case EXPR_SYMBOL:
        if (!expr->as.symbol.name || !expr->as.symbol.name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        return scope_has_variable(scope, expr->as.symbol.name) ? SEMANTIC_OK : SEMANTIC_UNDEFINED_VARIABLE;
    case EXPR_UNARY:
        return analyze_expr(expr->as.unary.operand, scope);
    case EXPR_BINARY: {
        SemanticStatus status = analyze_expr(expr->as.binary.left, scope);
        if (status != SEMANTIC_OK)
            return status;
        return analyze_expr(expr->as.binary.right, scope);
    }
    case EXPR_CALL: {
        if (!expr->as.call.name || !expr->as.call.name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        if (expr->as.call.argument_count && !expr->as.call.arguments)
            return SEMANTIC_INVALID_EXPRESSION;
        if (!scope_has_function(scope, expr->as.call.name))
            return SEMANTIC_UNDEFINED_FUNCTION;
        for (size_t i = 0; i < expr->as.call.argument_count; i++){
            SemanticStatus status = analyze_expr(expr->as.call.arguments[i], scope);
            if (status != SEMANTIC_OK)
                return status;
        }
        return SEMANTIC_OK;
    }
    }
    return SEMANTIC_INVALID_EXPRESSION;
}
static SemanticStatus analyze_function_params(const Stmt *stmt){
    size_t count = stmt->as.function.parameter_count;
    if (count && !stmt->as.function.parameters)
        return SEMANTIC_INVALID_EXPRESSION;
    for (size_t i = 0; i < count; i++){
        const char *name = stmt->as.function.parameters[i];
        if (!name || !name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        for (size_t j = 0; j < i; j++){
            if (strcmp(stmt->as.function.parameters[j], name) == 0)
                return SEMANTIC_DUPLICATE_PARAMETER;
        }
    }
    return SEMANTIC_OK;
}
static SemanticStatus analyze_block(const Stmt *stmt, Environment *scope, int in_function){
    if (stmt->as.block.statement_count && !stmt->as.block.statements)
        return SEMANTIC_INVALID_EXPRESSION;
    Environment local;
    environment_init_scope(&local, scope);
    SemanticStatus status = SEMANTIC_OK;
    /* Function names are visible throughout the block (allows mutual recursion). */
    for (size_t i = 0; i < stmt->as.block.statement_count && status == SEMANTIC_OK; i++){
        const Stmt *child = stmt->as.block.statements[i];
        if (child && child->kind == STMT_FUNCTION)
            status = declare_name(&local, child->as.function.name);
    }
    for (size_t i = 0; i < stmt->as.block.statement_count && status == SEMANTIC_OK; i++)
        status = analyze_stmt(stmt->as.block.statements[i], &local, in_function);
    environment_free(&local);
    return status;
}
static SemanticStatus analyze_stmt(const Stmt *stmt, Environment *scope, int in_function){
    if (!stmt)
        return SEMANTIC_INVALID_EXPRESSION;
    switch (stmt->kind){
    case STMT_EXPRESSION:
        return analyze_expr(stmt->as.expression, scope);
    case STMT_LET: {
        if (!stmt->as.let.name || !stmt->as.let.name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        SemanticStatus status = analyze_expr(stmt->as.let.initializer, scope);
        if (status != SEMANTIC_OK)
            return status;
        return declare_name(scope, stmt->as.let.name);
    }
    case STMT_FUNCTION: {
        if (!stmt->as.function.name || !stmt->as.function.name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        SemanticStatus status = analyze_function_params(stmt);
        if (status != SEMANTIC_OK)
            return status;
        /* Declared before the body is analyzed so recursion resolves. */
        status = declare_name(scope, stmt->as.function.name);
        if (status != SEMANTIC_OK)
            return status;
        Environment local;
        environment_init_scope(&local, scope);
        for (size_t i = 0; i < stmt->as.function.parameter_count && status == SEMANTIC_OK; i++)
            status = declare_name(&local, stmt->as.function.parameters[i]);
        if (status == SEMANTIC_OK)
            status = analyze_stmt(stmt->as.function.body, &local, 1);
        environment_free(&local);
        return status;
    }
    case STMT_BLOCK:
        return analyze_block(stmt, scope, in_function);
    case STMT_IF: {
        SemanticStatus status = analyze_expr(stmt->as.if_statement.condition, scope);
        if (status != SEMANTIC_OK)
            return status;
        status = analyze_stmt(stmt->as.if_statement.then_branch, scope, in_function);
        if (status != SEMANTIC_OK)
            return status;
        if (stmt->as.if_statement.else_branch)
            return analyze_stmt(stmt->as.if_statement.else_branch, scope, in_function);
        return SEMANTIC_OK;
    }
    case STMT_ASSIGN: {
        if (!stmt->as.assign.name || !stmt->as.assign.name[0])
            return SEMANTIC_INVALID_EXPRESSION;
        SemanticStatus status = analyze_expr(stmt->as.assign.value, scope);
        if (status != SEMANTIC_OK)
            return status;
        return scope_has_variable(scope, stmt->as.assign.name) ? SEMANTIC_OK : SEMANTIC_INVALID_ASSIGNMENT;
    }
    case STMT_WHILE: {
        SemanticStatus status = analyze_expr(stmt->as.while_statement.condition, scope);
        if (status != SEMANTIC_OK)
            return status;
        return analyze_stmt(stmt->as.while_statement.body, scope, in_function);
    }
    case STMT_RETURN: {
        if (!in_function)
            return SEMANTIC_INVALID_RETURN;
        if (stmt->as.return_statement.value)
            return analyze_expr(stmt->as.return_statement.value, scope);
        return SEMANTIC_OK;
    }
    }
    return SEMANTIC_INVALID_EXPRESSION;
}
SemanticStatus semantic_analyze_in(const Stmt *statement, const Environment *environment){
    if (!statement)
        return SEMANTIC_INVALID_EXPRESSION;
    Environment root;
    environment_init_scope(&root, environment);
    SemanticStatus status = analyze_stmt(statement, &root, 0);
    environment_free(&root);
    return status;
}
SemanticStatus semantic_analyze(const Stmt *statement){
    return semantic_analyze_in(statement, NULL);
}
const char *semantic_status_string(SemanticStatus status){
    switch (status){
    case SEMANTIC_OK: return "ok";
    case SEMANTIC_UNDEFINED_VARIABLE: return "undefined variable";
    case SEMANTIC_UNDEFINED_FUNCTION: return "undefined function";
    case SEMANTIC_DUPLICATE_PARAMETER: return "duplicate parameter";
    case SEMANTIC_INVALID_RETURN: return "return outside function";
    case SEMANTIC_INVALID_ASSIGNMENT: return "invalid assignment";
    case SEMANTIC_INVALID_EXPRESSION: return "invalid expression";
    case SEMANTIC_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid expression";
}
