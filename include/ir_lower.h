/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_LOWER_H
#define IR_LOWER_H
#include "ast.h"
#include "ir.h"
typedef enum {
    IR_LOWER_OK,
    IR_LOWER_INVALID_AST,
    IR_LOWER_UNSUPPORTED,
    IR_LOWER_OUT_OF_MEMORY
} IrLowerStatus;
typedef struct {
    IrLowerStatus status;
    const Stmt *statement;
    const Expr *expression;
    size_t line;
    size_t column;
} IrLowerDiagnostic;
IrLowerStatus ir_lower_statement(const Stmt *statement, IrModule **result);
IrLowerStatus ir_lower_statement_diag(const Stmt *statement, IrModule **result, IrLowerDiagnostic *diagnostic);
const char *ir_lower_status_string(IrLowerStatus status);
#endif
