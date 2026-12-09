/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SIMPLIFY_H
#define SIMPLIFY_H

#include "ast.h"

Expr *expr_simplify(const Expr *expr);

#endif
