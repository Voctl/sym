/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SEMANTIC_H
#define SEMANTIC_H
#include "ast.h"
#include "environment.h"
typedef enum {
    SEMANTIC_OK,
    SEMANTIC_UNDEFINED_VARIABLE,
    SEMANTIC_UNDEFINED_FUNCTION,
    SEMANTIC_DUPLICATE_PARAMETER,
    SEMANTIC_INVALID_RETURN,
    SEMANTIC_INVALID_ASSIGNMENT,
    SEMANTIC_INVALID_EXPRESSION,
    SEMANTIC_OUT_OF_MEMORY
} SemanticStatus;
typedef struct {
    SemanticStatus status;
    const Stmt *statement;
    const Expr *expression;
    const char *function_name;
    size_t line;
    size_t column;
} SemanticDiagnostic;
SemanticStatus semantic_analyze(const Stmt *statement);
SemanticStatus semantic_analyze_in(const Stmt *statement, const Environment *environment);
SemanticStatus semantic_analyze_in_diag(const Stmt *statement, const Environment *environment, SemanticDiagnostic *diagnostic);
const char *semantic_status_string(SemanticStatus status);
#endif
