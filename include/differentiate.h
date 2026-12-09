/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef DIFFERENTIATE_H
#define DIFFERENTIATE_H
#include "ast.h"
typedef enum {
    DIFF_OK,
    DIFF_INVALID_EXPRESSION,
    DIFF_UNSUPPORTED_EXPRESSION,
    DIFF_OUT_OF_MEMORY
} DiffStatus;
DiffStatus expr_differentiate(const Expr *expr, const char *variable, Expr **result);
const char *diff_status_string(DiffStatus status);
#endif
