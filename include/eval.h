/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */

#ifndef EVAL_H
#define EVAL_H

#include "ast.h"

typedef enum {
    EVAL_OK,
    EVAL_INVALID_EXPRESSION,
    EVAL_INVALID_NUMBER,
    EVAL_UNDEFINED_SYMBOL,
    EVAL_DIVISION_BY_ZERO,
    EVAL_MATH_ERROR
} EvalStatus;

EvalStatus eval_expression(const Expr *expr, double *result);

#endif
