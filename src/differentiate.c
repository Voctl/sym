/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <string.h>
#include "differentiate.h"
DiffStatus expr_differentiate(const Expr *expr, const char *variable, Expr **result){
    if (result)
        *result = NULL;
    if (!expr || !variable || !variable[0] || !result)
        return DIFF_INVALID_EXPRESSION;
    (void)expr;
    return DIFF_UNSUPPORTED_EXPRESSION;
}
const char *diff_status_string(DiffStatus status){
    switch (status){
    case DIFF_OK: return "ok";
    case DIFF_INVALID_EXPRESSION: return "invalid expression";
    case DIFF_UNSUPPORTED_EXPRESSION: return "unsupported expression";
    case DIFF_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid expression";
}
