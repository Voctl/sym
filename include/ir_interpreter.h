/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_INTERPRETER_H
#define IR_INTERPRETER_H
#include "ir.h"
/*
 * Executes a validated IR module starting at function "main" and stores
 * its result in *result. The module is never modified or freed.
 * Variable storage is a flat name map per call frame (the IR has no
 * scope instructions), so lexical shadowing and closures follow the
 * documented name-based limitations of the current IR representation.
 */
typedef enum {
    IR_INTERPRETER_OK,
    IR_INTERPRETER_INVALID_MODULE,
    IR_INTERPRETER_INVALID_IR,
    IR_INTERPRETER_UNDEFINED_VARIABLE,
    IR_INTERPRETER_UNDEFINED_FUNCTION,
    IR_INTERPRETER_INVALID_ARGUMENT_COUNT,
    IR_INTERPRETER_RUNTIME_ERROR,
    IR_INTERPRETER_LOOP_LIMIT,
    IR_INTERPRETER_RECURSION_LIMIT,
    IR_INTERPRETER_OUT_OF_MEMORY
} IrInterpreterStatus;
typedef struct {
    IrInterpreterStatus status;
    size_t function_index;
    size_t instruction_index;
    size_t line;
    size_t column;
} IrInterpreterDiagnostic;
IrInterpreterStatus ir_interpret(const IrModule *module, double *result);
IrInterpreterStatus ir_interpret_diag(const IrModule *module, double *result, IrInterpreterDiagnostic *diagnostic);
const char *ir_interpreter_status_string(IrInterpreterStatus status);
#endif
