/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef AST_H
#define AST_H
#include <stddef.h>
typedef enum {
    EXPR_NUMBER,
    EXPR_SYMBOL,
    EXPR_UNARY,
    EXPR_BINARY,
    EXPR_CALL
} ExprKind;
typedef enum {
    UNARY_POSITIVE,
    UNARY_NEGATIVE
} UnaryOp;
typedef enum {
    BINARY_ADD,
    BINARY_SUB,
    BINARY_MUL,
    BINARY_DIV,
    BINARY_POW
} BinaryOp;
typedef struct Expr Expr;
struct Expr {
    ExprKind kind;
    size_t line;
    size_t column;
    union {
        struct { char *lexeme; } number;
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
    STMT_LET
} StmtKind;
typedef struct Stmt Stmt;
struct Stmt {
    StmtKind kind;
    union {
        Expr *expression;
        struct {
            char *name;
            Expr *initializer;
        } let;
    } as;
};
Expr *expr_number(const char *lexeme, size_t length);
Expr *expr_symbol(const char *name, size_t length);
Expr *expr_unary(UnaryOp op, Expr *operand);
Expr *expr_binary(BinaryOp op, Expr *left, Expr *right);
Expr *expr_call(const char *name, size_t length, Expr **arguments, size_t argument_count);
void expr_free(Expr *expr);
Stmt *stmt_expression(Expr *expression);
Stmt *stmt_let(const char *name, size_t length, Expr *initializer);
void stmt_free(Stmt *stmt);
#endif
