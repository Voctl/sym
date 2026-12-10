/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef AST_H
#define AST_H
#include <stddef.h>
#include "sym_types.h"
typedef enum {
    EXPR_NUMBER,
    EXPR_BOOL,
    EXPR_SYMBOL,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CALL
} ExprKind;
typedef enum {
    UNARY_POSITIVE,
    UNARY_NEGATIVE,
    UNARY_NOT
} UnaryOp;
typedef enum {
    BINARY_ADD,
    BINARY_SUB,
    BINARY_MUL,
    BINARY_DIV,
    BINARY_POW,
    BINARY_EQ,
    BINARY_NE,
    BINARY_LT,
    BINARY_LE,
    BINARY_GT,
    BINARY_GE,
    BINARY_AND,
    BINARY_OR,
    BINARY_MOD
} BinaryOp;
typedef struct Expr Expr;
struct Expr {
    ExprKind kind;
    size_t line;
    size_t column;
    union {
        struct { char *lexeme; } number;
        struct { int value; } boolean;
        struct { char *name; } symbol;
        struct { UnaryOp op; Expr *operand; } unary;
        struct { BinaryOp op; Expr *left; Expr *right; } binary;
        struct {
            char *name;
            Expr **arguments;
            size_t argument_count;
        } call;
    } as;
};
typedef enum {
    STMT_EXPRESSION,
    STMT_LET,
    STMT_FUNCTION,
    STMT_BLOCK,
    STMT_IF,
    STMT_ASSIGN,
    STMT_WHILE,
    STMT_RETURN
} StmtKind;
typedef struct Stmt Stmt;
struct Stmt {
    StmtKind kind;
    size_t line;
    size_t column;
    union {
        Expr *expression;
        struct {
            char *name;
            Expr *initializer;
            SymType type;
        } let;
        struct {
            char *name;
            char **parameters;
            size_t parameter_count;
            SymType *parameter_types;
            SymType return_type;
            Stmt *body;
        } function;
        struct {
            Stmt **statements;
            size_t statement_count;
        } block;
        struct {
            Expr *condition;
            Stmt *then_branch;
            Stmt *else_branch;
        } if_statement;
        struct {
            char *name;
            Expr *value;
        } assign;
        struct {
            Expr *condition;
            Stmt *body;
        } while_statement;
        struct {
            Expr *value;
        } return_statement;
    } as;
};
Expr *expr_number(const char *lexeme, size_t length);
Expr *expr_bool(int value);
Expr *expr_symbol(const char *name, size_t length);
Expr *expr_unary(UnaryOp op, Expr *operand);
Expr *expr_binary(BinaryOp op, Expr *left, Expr *right);
Expr *expr_call(const char *name, size_t length, Expr **arguments, size_t argument_count);
void expr_free(Expr *expr);
Stmt *stmt_expression(Expr *expression);
Stmt *stmt_let(const char *name, size_t length, Expr *initializer);
Stmt *stmt_function(const char *name, size_t length, char **parameters, size_t parameter_count, Stmt *body);
Stmt *stmt_block(Stmt **statements, size_t statement_count);
Stmt *stmt_if(Expr *condition, Stmt *then_branch, Stmt *else_branch);
Stmt *stmt_assign(const char *name, size_t length, Expr *value);
Stmt *stmt_while(Expr *condition, Stmt *body);
Stmt *stmt_return(Expr *value);
void stmt_free(Stmt *stmt);
#endif
