/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_OPT_H
#define IR_OPT_H
#include "ir.h"
typedef enum {
    IR_OPT_OK,
    IR_OPT_INVALID_MODULE,
    IR_OPT_INVALID_IR,
    IR_OPT_OUT_OF_MEMORY
} IrOptStatus;
typedef struct {
    int constant_folding;
    int constant_propagation;
    int copy_propagation;
    int dead_code;
    int unreachable_code;
    int algebraic;
} IrOptOptions;
IrOptOptions ir_opt_default_options(void);
IrOptStatus ir_optimize_module(const IrModule *input, const IrOptOptions *options, IrModule **result);
IrOptStatus ir_optimize_function(const IrFunction *input, const IrOptOptions *options, IrFunction **result);
const char *ir_opt_status_string(IrOptStatus status);
#endif
