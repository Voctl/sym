/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include "typecheck.h"
#include "eval.h"
typedef struct {
    char *name;
    SymType type;
} VarBinding;
typedef struct VarScope {
    VarBinding *bindings;
    size_t count;
    size_t capacity;
    struct VarScope *parent;
} VarScope;
typedef struct {
    char *name;
    SymType *parameter_types;
    size_t parameter_count;
    SymType return_type;
} FuncBinding;
typedef struct FuncScope {
    FuncBinding *bindings;
    size_t count;
    size_t capacity;
    struct FuncScope *parent;
} FuncScope;
typedef struct {
    VarScope *vars;
    FuncScope *funcs;
    SymType current_return;
    const char *current_function;
    int in_function;
    int typed;
    TypeDiagnostic *diag;
} Checker;
static void diag_expr(Checker *checker, TypecheckStatus status, const Expr *expr, SymType expected, SymType actual){
    if (!checker->diag || checker->diag->status != TYPECHECK_OK)
        return;
    checker->diag->status = status;
    checker->diag->expression = expr;
    checker->diag->statement = NULL;
    checker->diag->function_name = checker->current_function;
    checker->diag->expected = expected;
    checker->diag->actual = actual;
    checker->diag->line = expr ? expr->line : 0;
    checker->diag->column = expr ? expr->column : 0;
}
static void diag_stmt(Checker *checker, TypecheckStatus status, const Stmt *stmt, SymType expected, SymType actual){
    if (!checker->diag || checker->diag->status != TYPECHECK_OK)
        return;
    checker->diag->status = status;
    checker->diag->statement = stmt;
    checker->diag->expression = NULL;
    checker->diag->function_name = checker->current_function;
    checker->diag->expected = expected;
    checker->diag->actual = actual;
    checker->diag->line = stmt ? stmt->line : 0;
    checker->diag->column = stmt ? stmt->column : 0;
}
static char *copy_string(const char *text){
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (!copy)
        return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}
static void var_scope_free_chain(VarScope *scope){
    while (scope){
        VarScope *parent = scope->parent;
        for (size_t i = 0; i < scope->count; i++)
            free(scope->bindings[i].name);
        free(scope->bindings);
        free(scope);
        scope = parent;
    }
}
static void func_scope_free_chain(FuncScope *scope){
    while (scope){
        FuncScope *parent = scope->parent;
        for (size_t i = 0; i < scope->count; i++){
            free(scope->bindings[i].name);
            free(scope->bindings[i].parameter_types);
        }
        free(scope->bindings);
        free(scope);
        scope = parent;
    }
}
static int var_scope_enter(Checker *checker){
    VarScope *scope = calloc(1, sizeof(*scope));
    if (!scope)
        return 0;
    scope->parent = checker->vars;
    checker->vars = scope;
    return 1;
}
static int func_scope_enter(Checker *checker){
    FuncScope *scope = calloc(1, sizeof(*scope));
    if (!scope)
        return 0;
    scope->parent = checker->funcs;
    checker->funcs = scope;
    return 1;
}
static void var_scope_exit(Checker *checker){
    VarScope *scope = checker->vars;
    if (!scope)
        return;
    checker->vars = scope->parent;
    scope->parent = NULL;
    var_scope_free_chain(scope);
}
static void func_scope_exit(Checker *checker){
    FuncScope *scope = checker->funcs;
    if (!scope)
        return;
    checker->funcs = scope->parent;
    scope->parent = NULL;
    func_scope_free_chain(scope);
}
static int var_declare(Checker *checker, const char *name, SymType type){
    VarScope *scope = checker->vars;
    if (!scope)
        return 0;
    for (size_t i = 0; i < scope->count; i++){
        if (strcmp(scope->bindings[i].name, name) == 0){
            scope->bindings[i].type = type;
            return 1;
        }
    }
    if (scope->count == scope->capacity){
        size_t next = scope->capacity ? scope->capacity * 2 : 8;
        VarBinding *items = realloc(scope->bindings, next * sizeof(*items));
        if (!items)
            return 0;
        scope->bindings = items;
        scope->capacity = next;
    }
    char *copy = copy_string(name);
    if (!copy)
        return 0;
    scope->bindings[scope->count].name = copy;
    scope->bindings[scope->count].type = type;
    scope->count++;
    return 1;
}
static int var_lookup(const Checker *checker, const char *name, SymType *out){
    for (const VarScope *scope = checker->vars; scope; scope = scope->parent){
        for (size_t i = 0; i < scope->count; i++){
            if (strcmp(scope->bindings[i].name, name) == 0){
                *out = scope->bindings[i].type;
                return 1;
            }
        }
    }
    return 0;
}
static const FuncBinding *func_lookup(const Checker *checker, const char *name){
    for (const FuncScope *scope = checker->funcs; scope; scope = scope->parent){
        for (size_t i = 0; i < scope->count; i++){
            if (strcmp(scope->bindings[i].name, name) == 0)
                return &scope->bindings[i];
        }
    }
    return NULL;
}
static SymType parameter_type_of(const Stmt *function_stmt, size_t index){
    if (function_stmt->as.function.parameter_types &&
        function_stmt->as.function.parameter_types[index] != SYM_TYPE_INVALID)
        return function_stmt->as.function.parameter_types[index];
    return SYM_TYPE_F64;
}
static int func_declare(Checker *checker, const Stmt *function_stmt){
    FuncScope *scope = checker->funcs;
    if (!scope || !function_stmt->as.function.name)
        return 0;
    const char *name = function_stmt->as.function.name;
    size_t count = function_stmt->as.function.parameter_count;
    for (size_t i = 0; i < scope->count; i++){
        if (strcmp(scope->bindings[i].name, name) == 0){
            free(scope->bindings[i].parameter_types);
            scope->bindings[i].parameter_types = NULL;
            scope->bindings[i].parameter_count = count;
        }
    }
    size_t slot = 0;
    int found = 0;
    for (size_t i = 0; i < scope->count; i++){
        if (strcmp(scope->bindings[i].name, name) == 0){
            slot = i;
            found = 1;
            break;
        }
    }
    if (!found){
        if (scope->count == scope->capacity){
            size_t next = scope->capacity ? scope->capacity * 2 : 8;
            FuncBinding *items = realloc(scope->bindings, next * sizeof(*items));
            if (!items)
                return 0;
            scope->bindings = items;
            scope->capacity = next;
        }
        slot = scope->count++;
        scope->bindings[slot].name = copy_string(name);
        if (!scope->bindings[slot].name)
            return 0;
        scope->bindings[slot].parameter_types = NULL;
        scope->bindings[slot].parameter_count = count;
    }
    SymType *types = NULL;
    if (count){
        types = malloc(count * sizeof(*types));
        if (!types)
            return 0;
        for (size_t i = 0; i < count; i++)
            types[i] = parameter_type_of(function_stmt, i);
    }
    free(scope->bindings[slot].parameter_types);
    scope->bindings[slot].parameter_types = types;
    scope->bindings[slot].parameter_count = count;
    scope->bindings[slot].return_type = function_stmt->as.function.return_type != SYM_TYPE_INVALID
        ? function_stmt->as.function.return_type : SYM_TYPE_F64;
    return 1;
}
static int compatible(const Checker *checker, SymType expected, SymType actual, int actual_is_literal){
    if (expected == SYM_TYPE_INVALID)
        return actual == SYM_TYPE_F64 || actual == SYM_TYPE_I64 || actual == SYM_TYPE_BOOL;
    if (expected == actual)
        return 1;
    if (expected == SYM_TYPE_F64 && actual == SYM_TYPE_I64 && actual_is_literal)
        return 1;
    /* Integer literals also fit an i32 expectation (the main return
     * type), and an i32 value widens to i64 losslessly. */
    if (expected == SYM_TYPE_I32 && actual == SYM_TYPE_I64 && actual_is_literal)
        return 1;
    if (expected == SYM_TYPE_I64 && actual == SYM_TYPE_I32)
        return 1;
    /* Legacy contexts keep the original numeric meaning of boolean
     * values (0.0/1.0); typed contexts never convert implicitly. */
    if (!checker->typed && expected == SYM_TYPE_F64 && actual == SYM_TYPE_BOOL)
        return 1;
    return 0;
}
static TypecheckStatus check_annotation(Checker *checker, const Stmt *stmt, SymType type){
    if (type != SYM_TYPE_INVALID && !sym_type_lowering_supported(type)){
        diag_stmt(checker, TYPECHECK_UNSUPPORTED_TYPE, stmt, SYM_TYPE_INVALID, type);
        return TYPECHECK_UNSUPPORTED_TYPE;
    }
    return TYPECHECK_OK;
}
static TypecheckStatus check_expr(Checker *checker, const Expr *expr, SymType *out_type, int *out_literal);
static TypecheckStatus check_stmt(Checker *checker, const Stmt *stmt);
static int is_float_literal(const char *lexeme){
    return lexeme && (strchr(lexeme, '.') || strchr(lexeme, 'e') || strchr(lexeme, 'E'));
}
static TypecheckStatus check_call(Checker *checker, const Expr *expr, SymType *out_type, int *out_literal){
    *out_literal = 0;
    const char *name = expr->as.call.name;
    size_t count = expr->as.call.argument_count;
    if (eval_is_builtin_function(name)){
        if (strcmp(name, "to_i64") == 0){
            if (count != 1){
                diag_expr(checker, TYPECHECK_WRONG_ARGUMENT_COUNT, expr, SYM_TYPE_I64, SYM_TYPE_INVALID);
                return TYPECHECK_WRONG_ARGUMENT_COUNT;
            }
            SymType arg = SYM_TYPE_INVALID;
            int literal = 0;
            TypecheckStatus status = check_expr(checker, expr->as.call.arguments[0], &arg, &literal);
            if (status != TYPECHECK_OK)
                return status;
            *out_type = SYM_TYPE_I64;
            return TYPECHECK_OK;
        }
        if (strcmp(name, "to_i32") == 0){
            if (count != 1){
                diag_expr(checker, TYPECHECK_WRONG_ARGUMENT_COUNT, expr, SYM_TYPE_I32, SYM_TYPE_INVALID);
                return TYPECHECK_WRONG_ARGUMENT_COUNT;
            }
            SymType arg = SYM_TYPE_INVALID;
            int literal = 0;
            TypecheckStatus status = check_expr(checker, expr->as.call.arguments[0], &arg, &literal);
            if (status != TYPECHECK_OK)
                return status;
            *out_type = SYM_TYPE_I32;
            return TYPECHECK_OK;
        }
        if (strcmp(name, "to_f64") == 0){
            if (count != 1){
                diag_expr(checker, TYPECHECK_WRONG_ARGUMENT_COUNT, expr, SYM_TYPE_F64, SYM_TYPE_INVALID);
                return TYPECHECK_WRONG_ARGUMENT_COUNT;
            }
            SymType arg = SYM_TYPE_INVALID;
            int literal = 0;
            TypecheckStatus status = check_expr(checker, expr->as.call.arguments[0], &arg, &literal);
            if (status != TYPECHECK_OK)
                return status;
            *out_type = SYM_TYPE_F64;
            return TYPECHECK_OK;
        }
        size_t expected = strcmp(name, "input") == 0 ? 0 :
                          strcmp(name, "pow") == 0 ? 2 : 1;
        if (count != expected){
            diag_expr(checker, TYPECHECK_WRONG_ARGUMENT_COUNT, expr, SYM_TYPE_F64, SYM_TYPE_INVALID);
            return TYPECHECK_WRONG_ARGUMENT_COUNT;
        }
        for (size_t i = 0; i < count; i++){
            SymType arg = SYM_TYPE_INVALID;
            int literal = 0;
            TypecheckStatus status = check_expr(checker, expr->as.call.arguments[i], &arg, &literal);
            if (status != TYPECHECK_OK)
                return status;
            if (!compatible(checker, SYM_TYPE_F64, arg, literal)){
                diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_F64, arg);
                return TYPECHECK_TYPE_MISMATCH;
            }
        }
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    const FuncBinding *target = func_lookup(checker, name);
    if (!target){
        diag_expr(checker, TYPECHECK_UNDEFINED_FUNCTION, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
        return TYPECHECK_UNDEFINED_FUNCTION;
    }
    if (count != target->parameter_count){
        diag_expr(checker, TYPECHECK_WRONG_ARGUMENT_COUNT, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
        return TYPECHECK_WRONG_ARGUMENT_COUNT;
    }
    /* Copy the signature first: checking an argument cannot mutate
     * the binding, but keep the values in locals for clarity. */
    SymType return_type = target->return_type;
    for (size_t i = 0; i < count; i++){
        SymType arg = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, expr->as.call.arguments[i], &arg, &literal);
        if (status != TYPECHECK_OK)
            return status;
        if (!compatible(checker, target->parameter_types[i], arg, literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, target->parameter_types[i], arg);
            return TYPECHECK_TYPE_MISMATCH;
        }
    }
    *out_type = return_type;
    return TYPECHECK_OK;
}
static TypecheckStatus check_binary(Checker *checker, const Expr *expr, SymType *out_type, int *out_literal){
    *out_literal = 0;
    SymType left = SYM_TYPE_INVALID;
    SymType right = SYM_TYPE_INVALID;
    int left_literal = 0;
    int right_literal = 0;
    TypecheckStatus status = check_expr(checker, expr->as.binary.left, &left, &left_literal);
    if (status != TYPECHECK_OK)
        return status;
    status = check_expr(checker, expr->as.binary.right, &right, &right_literal);
    if (status != TYPECHECK_OK)
        return status;
    BinaryOp op = expr->as.binary.op;
    if (op == BINARY_AND || op == BINARY_OR){
        if (checker->typed){
            if (!compatible(checker, SYM_TYPE_BOOL, left, left_literal)){
                diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_BOOL, left);
                return TYPECHECK_TYPE_MISMATCH;
            }
            if (!compatible(checker, SYM_TYPE_BOOL, right, right_literal)){
                diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_BOOL, right);
                return TYPECHECK_TYPE_MISMATCH;
            }
            *out_type = SYM_TYPE_BOOL;
        } else {
            *out_type = SYM_TYPE_BOOL;
        }
        return TYPECHECK_OK;
    }
    if (op == BINARY_MOD){
        if (left == SYM_TYPE_I64 && right == SYM_TYPE_I64){
            *out_type = SYM_TYPE_I64;
            *out_literal = left_literal && right_literal;
            return TYPECHECK_OK;
        }
        diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_I64,
                  left != SYM_TYPE_I64 ? left : right);
        return TYPECHECK_TYPE_MISMATCH;
    }
    if (op == BINARY_EQ || op == BINARY_NE || op == BINARY_LT ||
        op == BINARY_LE || op == BINARY_GT || op == BINARY_GE){
        if (!checker->typed){
            /* Legacy comparisons accept any numeric/boolean mix:
             * boolean values are the numbers 0 and 1 here. */
        } else if (!compatible(checker, left, right, right_literal) && !compatible(checker, right, left, left_literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, left, right);
            return TYPECHECK_TYPE_MISMATCH;
        }
        *out_type = SYM_TYPE_BOOL;
        return TYPECHECK_OK;
    }
    if (op == BINARY_POW){
        if (!compatible(checker, SYM_TYPE_F64, left, left_literal) || !compatible(checker, SYM_TYPE_F64, right, right_literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_F64,
                      left == SYM_TYPE_I64 && !left_literal ? left : right);
            return TYPECHECK_TYPE_MISMATCH;
        }
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    /* Arithmetic: both integer yields integer; an integer literal
     * adapts to a floating operand; anything else must already match. */
    if (left == SYM_TYPE_I64 && right == SYM_TYPE_I64){
        *out_type = SYM_TYPE_I64;
        *out_literal = left_literal && right_literal;
        return TYPECHECK_OK;
    }
    if (left == SYM_TYPE_F64 && right == SYM_TYPE_F64){
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    if (left == SYM_TYPE_F64 && right == SYM_TYPE_I64 && right_literal){
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    if (left == SYM_TYPE_I64 && left_literal && right == SYM_TYPE_F64){
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    if (!checker->typed && left == SYM_TYPE_BOOL && right == SYM_TYPE_F64){
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    if (!checker->typed && left == SYM_TYPE_F64 && right == SYM_TYPE_BOOL){
        *out_type = SYM_TYPE_F64;
        return TYPECHECK_OK;
    }
    if (!checker->typed && (left == SYM_TYPE_BOOL || right == SYM_TYPE_BOOL)){
        SymType other = left == SYM_TYPE_BOOL ? right : left;
        if (other == SYM_TYPE_BOOL || other == SYM_TYPE_F64){
            *out_type = SYM_TYPE_F64;
            return TYPECHECK_OK;
        }
        if (other == SYM_TYPE_I64){
            *out_type = SYM_TYPE_F64;
            return TYPECHECK_OK;
        }
    }
    diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, left, right);
    return TYPECHECK_TYPE_MISMATCH;
}
static TypecheckStatus check_expr(Checker *checker, const Expr *expr, SymType *out_type, int *out_literal){
    *out_type = SYM_TYPE_INVALID;
    *out_literal = 0;
    if (!expr){
        diag_expr(checker, TYPECHECK_INVALID_EXPRESSION, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
        return TYPECHECK_INVALID_EXPRESSION;
    }
    switch (expr->kind){
    case EXPR_NUMBER:
        if (!expr->as.number.lexeme){
            diag_expr(checker, TYPECHECK_INVALID_EXPRESSION, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        *out_type = is_float_literal(expr->as.number.lexeme) ? SYM_TYPE_F64 : SYM_TYPE_I64;
        *out_literal = 1;
        return TYPECHECK_OK;
    case EXPR_BOOL:
        *out_type = SYM_TYPE_BOOL;
        *out_literal = 1;
        return TYPECHECK_OK;
    case EXPR_SYMBOL: {
        if (!expr->as.symbol.name || !expr->as.symbol.name[0]){
            diag_expr(checker, TYPECHECK_INVALID_EXPRESSION, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        if (!var_lookup(checker, expr->as.symbol.name, out_type)){
            /* A function name used as a value is not a variable in
             * this language, and a call target is handled by calls. */
            diag_expr(checker, TYPECHECK_UNDEFINED_VARIABLE, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_UNDEFINED_VARIABLE;
        }
        return TYPECHECK_OK;
    }
    case EXPR_UNARY: {
        SymType operand = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, expr->as.unary.operand, &operand, &literal);
        if (status != TYPECHECK_OK)
            return status;
        if (expr->as.unary.op == UNARY_NOT){
            if (checker->typed && !compatible(checker, SYM_TYPE_BOOL, operand, literal)){
                diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_BOOL, operand);
                return TYPECHECK_TYPE_MISMATCH;
            }
            *out_type = SYM_TYPE_BOOL;
            *out_literal = 0;
            return TYPECHECK_OK;
        }
        if (operand == SYM_TYPE_BOOL && !checker->typed && expr->as.unary.op == UNARY_NEGATIVE){
            *out_type = SYM_TYPE_F64;
            *out_literal = 0;
            return TYPECHECK_OK;
        }
        if (operand == SYM_TYPE_BOOL && checker->typed){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, expr, SYM_TYPE_I64, operand);
            return TYPECHECK_TYPE_MISMATCH;
        }
        *out_type = operand;
        *out_literal = literal;
        return TYPECHECK_OK;
    }
    case EXPR_BINARY:
        return check_binary(checker, expr, out_type, out_literal);
    case EXPR_CALL:
        return check_call(checker, expr, out_type, out_literal);
    }
    diag_expr(checker, TYPECHECK_INVALID_EXPRESSION, expr, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
    return TYPECHECK_INVALID_EXPRESSION;
}
static TypecheckStatus check_block(Checker *checker, const Stmt *stmt){
    if (!var_scope_enter(checker) || !func_scope_enter(checker)){
        diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
        return TYPECHECK_OUT_OF_MEMORY;
    }
    TypecheckStatus status = TYPECHECK_OK;
    for (size_t i = 0; i < stmt->as.block.statement_count && status == TYPECHECK_OK; i++){
        const Stmt *child = stmt->as.block.statements[i];
        if (child && child->kind == STMT_FUNCTION && !func_declare(checker, child)){
            diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, child, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            status = TYPECHECK_OUT_OF_MEMORY;
        }
    }
    for (size_t i = 0; i < stmt->as.block.statement_count && status == TYPECHECK_OK; i++)
        status = check_stmt(checker, stmt->as.block.statements[i]);
    func_scope_exit(checker);
    var_scope_exit(checker);
    return status;
}
static TypecheckStatus check_function_body_implicit(Checker *checker, const Stmt *body, SymType return_type){
    if (return_type == SYM_TYPE_INVALID)
        return TYPECHECK_OK;
    const Stmt *last = body;
    if (body->kind == STMT_BLOCK){
        if (!body->as.block.statement_count)
            return TYPECHECK_OK;
        last = body->as.block.statements[body->as.block.statement_count - 1];
    }
    if (!last || last->kind != STMT_EXPRESSION)
        return TYPECHECK_OK;
    /* Re-checking the expression is side-effect free in the checker
     * and keeps the implicit-value rule in one place. */
    SymType type = SYM_TYPE_INVALID;
    int literal = 0;
    TypecheckStatus status = check_expr(checker, last->as.expression, &type, &literal);
    if (status != TYPECHECK_OK)
        return status;
    if (!compatible(checker, return_type, type, literal)){
        diag_expr(checker, TYPECHECK_TYPE_MISMATCH, last->as.expression, return_type, type);
        return TYPECHECK_TYPE_MISMATCH;
    }
    return TYPECHECK_OK;
}
static TypecheckStatus check_stmt(Checker *checker, const Stmt *stmt){
    if (!stmt){
        diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
        return TYPECHECK_INVALID_EXPRESSION;
    }
    switch (stmt->kind){
    case STMT_EXPRESSION: {
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        return check_expr(checker, stmt->as.expression, &type, &literal);
    }
    case STMT_LET: {
        if (!stmt->as.let.name || !stmt->as.let.name[0] || !stmt->as.let.initializer){
            diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        TypecheckStatus status = check_annotation(checker, stmt, stmt->as.let.type);
        if (status != TYPECHECK_OK)
            return status;
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        status = check_expr(checker, stmt->as.let.initializer, &type, &literal);
        if (status != TYPECHECK_OK)
            return status;
        SymType declared = stmt->as.let.type;
        if (declared != SYM_TYPE_INVALID && !compatible(checker, declared, type, literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, stmt->as.let.initializer, declared, type);
            return TYPECHECK_TYPE_MISMATCH;
        }
        if (!var_declare(checker, stmt->as.let.name, declared != SYM_TYPE_INVALID ? declared : SYM_TYPE_F64)){
            diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_OUT_OF_MEMORY;
        }
        return TYPECHECK_OK;
    }
    case STMT_FUNCTION: {
        if (!stmt->as.function.name || !stmt->as.function.name[0] || !stmt->as.function.body){
            diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        size_t count = stmt->as.function.parameter_count;
        if (count && !stmt->as.function.parameters){
            diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        for (size_t i = 0; i < count; i++){
            if (!stmt->as.function.parameters[i] || !stmt->as.function.parameters[i][0]){
                diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
                return TYPECHECK_INVALID_EXPRESSION;
            }
            for (size_t j = 0; j < i; j++){
                if (strcmp(stmt->as.function.parameters[j], stmt->as.function.parameters[i]) == 0){
                    diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
                    return TYPECHECK_INVALID_EXPRESSION;
                }
            }
            if (stmt->as.function.parameter_types){
                TypecheckStatus status = check_annotation(checker, stmt, stmt->as.function.parameter_types[i]);
                if (status != TYPECHECK_OK)
                    return status;
            }
        }
        TypecheckStatus status;
        if (stmt->as.function.return_type == SYM_TYPE_I32){
            int is_entry_main = strcmp(stmt->as.function.name, "main") == 0 && !checker->in_function;
            if (!is_entry_main || count != 0){
                diag_stmt(checker, TYPECHECK_UNSUPPORTED_TYPE, stmt, SYM_TYPE_INVALID, SYM_TYPE_I32);
                return TYPECHECK_UNSUPPORTED_TYPE;
            }
            status = TYPECHECK_OK;
        } else {
            status = check_annotation(checker, stmt, stmt->as.function.return_type);
            if (status != TYPECHECK_OK)
                return status;
        }
        if (!func_declare(checker, stmt)){
            diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_OUT_OF_MEMORY;
        }
        SymType saved_return = checker->current_return;
        const char *saved_function = checker->current_function;
        int saved_in_function = checker->in_function;
        int saved_typed = checker->typed;
        int fn_typed = checker->typed || stmt->as.function.return_type != SYM_TYPE_INVALID;
        for (size_t pi = 0; pi < count && !fn_typed; pi++){
            if (stmt->as.function.parameter_types && stmt->as.function.parameter_types[pi] != SYM_TYPE_INVALID)
                fn_typed = 1;
        }
        checker->current_return = stmt->as.function.return_type;
        checker->current_function = stmt->as.function.name;
        checker->in_function = 1;
        checker->typed = fn_typed;
        if (!var_scope_enter(checker)){
            checker->current_return = saved_return;
            checker->current_function = saved_function;
            checker->in_function = saved_in_function;
            checker->typed = saved_typed;
            diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_OUT_OF_MEMORY;
        }
        status = TYPECHECK_OK;
        for (size_t i = 0; i < count && status == TYPECHECK_OK; i++){
            if (!var_declare(checker, stmt->as.function.parameters[i], parameter_type_of(stmt, i))){
                diag_stmt(checker, TYPECHECK_OUT_OF_MEMORY, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
                status = TYPECHECK_OUT_OF_MEMORY;
            }
        }
        if (status == TYPECHECK_OK)
            status = check_stmt(checker, stmt->as.function.body);
        if (status == TYPECHECK_OK)
            status = check_function_body_implicit(checker, stmt->as.function.body, stmt->as.function.return_type);
        var_scope_exit(checker);
        checker->current_return = saved_return;
        checker->current_function = saved_function;
        checker->in_function = saved_in_function;
        checker->typed = saved_typed;
        return status;
    }
    case STMT_BLOCK:
        return check_block(checker, stmt);
    case STMT_IF: {
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, stmt->as.if_statement.condition, &type, &literal);
        if (status != TYPECHECK_OK)
            return status;
        if (checker->typed && type != SYM_TYPE_BOOL){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, stmt->as.if_statement.condition, SYM_TYPE_BOOL, type);
            return TYPECHECK_TYPE_MISMATCH;
        }
        status = check_stmt(checker, stmt->as.if_statement.then_branch);
        if (status != TYPECHECK_OK)
            return status;
        if (stmt->as.if_statement.else_branch)
            return check_stmt(checker, stmt->as.if_statement.else_branch);
        return TYPECHECK_OK;
    }
    case STMT_WHILE: {
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, stmt->as.while_statement.condition, &type, &literal);
        if (status != TYPECHECK_OK)
            return status;
        if (checker->typed && type != SYM_TYPE_BOOL){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, stmt->as.while_statement.condition, SYM_TYPE_BOOL, type);
            return TYPECHECK_TYPE_MISMATCH;
        }
        return check_stmt(checker, stmt->as.while_statement.body);
    }
    case STMT_ASSIGN: {
        if (!stmt->as.assign.name || !stmt->as.assign.name[0] || !stmt->as.assign.value){
            diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_EXPRESSION;
        }
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, stmt->as.assign.value, &type, &literal);
        if (status != TYPECHECK_OK)
            return status;
        SymType declared = SYM_TYPE_INVALID;
        if (!var_lookup(checker, stmt->as.assign.name, &declared)){
            diag_stmt(checker, TYPECHECK_UNDEFINED_VARIABLE, stmt, SYM_TYPE_INVALID, type);
            return TYPECHECK_UNDEFINED_VARIABLE;
        }
        if (!compatible(checker, declared, type, literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, stmt->as.assign.value, declared, type);
            return TYPECHECK_TYPE_MISMATCH;
        }
        return TYPECHECK_OK;
    }
    case STMT_RETURN: {
        if (!checker->in_function){
            diag_stmt(checker, TYPECHECK_INVALID_RETURN, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
            return TYPECHECK_INVALID_RETURN;
        }
        if (!stmt->as.return_statement.value){
            if (checker->current_return != SYM_TYPE_INVALID){
                diag_stmt(checker, TYPECHECK_TYPE_MISMATCH, stmt, checker->current_return, SYM_TYPE_VOID);
                return TYPECHECK_TYPE_MISMATCH;
            }
            return TYPECHECK_OK;
        }
        SymType type = SYM_TYPE_INVALID;
        int literal = 0;
        TypecheckStatus status = check_expr(checker, stmt->as.return_statement.value, &type, &literal);
        if (status != TYPECHECK_OK)
            return status;
        if (checker->current_return != SYM_TYPE_INVALID &&
            !compatible(checker, checker->current_return, type, literal)){
            diag_expr(checker, TYPECHECK_TYPE_MISMATCH, stmt->as.return_statement.value, checker->current_return, type);
            return TYPECHECK_TYPE_MISMATCH;
        }
        return TYPECHECK_OK;
    }
    }
    diag_stmt(checker, TYPECHECK_INVALID_EXPRESSION, stmt, SYM_TYPE_INVALID, SYM_TYPE_INVALID);
    return TYPECHECK_INVALID_EXPRESSION;
}
TypecheckStatus typecheck_statement(const Stmt *statement, TypeDiagnostic *diagnostic){
    if (diagnostic){
        memset(diagnostic, 0, sizeof(*diagnostic));
        diagnostic->expected = SYM_TYPE_INVALID;
        diagnostic->actual = SYM_TYPE_INVALID;
    }
    if (!statement){
        if (diagnostic)
            diagnostic->status = TYPECHECK_INVALID_EXPRESSION;
        return TYPECHECK_INVALID_EXPRESSION;
    }
    Checker checker;
    memset(&checker, 0, sizeof(checker));
    checker.diag = diagnostic;
    checker.current_return = SYM_TYPE_INVALID;
    if (!var_scope_enter(&checker) || !func_scope_enter(&checker)){
        if (diagnostic)
            diagnostic->status = TYPECHECK_OUT_OF_MEMORY;
        var_scope_free_chain(checker.vars);
        func_scope_free_chain(checker.funcs);
        return TYPECHECK_OUT_OF_MEMORY;
    }
    TypecheckStatus status = check_stmt(&checker, statement);
    var_scope_free_chain(checker.vars);
    func_scope_free_chain(checker.funcs);
    if (diagnostic && diagnostic->status == TYPECHECK_OK)
        diagnostic->status = status;
    return status;
}
const char *typecheck_status_string(TypecheckStatus status){
    switch (status){
    case TYPECHECK_OK: return "ok";
    case TYPECHECK_TYPE_MISMATCH: return "type mismatch";
    case TYPECHECK_UNDEFINED_VARIABLE: return "undefined variable";
    case TYPECHECK_UNDEFINED_FUNCTION: return "undefined function";
    case TYPECHECK_WRONG_ARGUMENT_COUNT: return "wrong number of arguments";
    case TYPECHECK_INVALID_RETURN: return "return outside function";
    case TYPECHECK_UNSUPPORTED_TYPE: return "type not supported by this compiler stage";
    case TYPECHECK_INVALID_EXPRESSION: return "invalid expression";
    case TYPECHECK_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid expression";
}
