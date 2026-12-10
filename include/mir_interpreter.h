/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef MIR_INTERPRETER_H
#define MIR_INTERPRETER_H
#include <stddef.h>
#include "mir.h"
/*
 * Executes a validated MIR module starting at function "main" and stores
 * its result in *result (integer results are converted to double). The
 * module is never modified or freed. Execution is bounded by fixed
 * instruction and call-depth limits, matching the IR interpreter.
 */
typedef enum {
    MIR_INTERPRETER_OK,
    MIR_INTERPRETER_INVALID_MODULE,
    MIR_INTERPRETER_INVALID_MIR,
    MIR_INTERPRETER_INVALID_REGISTER,
    MIR_INTERPRETER_INVALID_SLOT,
    MIR_INTERPRETER_UNDEFINED_VARIABLE,
    MIR_INTERPRETER_UNDEFINED_FUNCTION,
    MIR_INTERPRETER_INVALID_ARGUMENT_COUNT,
    MIR_INTERPRETER_RUNTIME_ERROR,
    MIR_INTERPRETER_LOOP_LIMIT,
    MIR_INTERPRETER_RECURSION_LIMIT,
    MIR_INTERPRETER_OUT_OF_MEMORY
} MirInterpreterStatus;
typedef struct {
    MirInterpreterStatus status;
    size_t function_index;
    size_t block_id;
    size_t instruction_index;
    size_t line;
    size_t column;
} MirInterpreterDiagnostic;
MirInterpreterStatus mir_interpret(const MirModule *module, double *result);
MirInterpreterStatus mir_interpret_diag(const MirModule *module, double *result, MirInterpreterDiagnostic *diagnostic);
const char *mir_interpreter_status_string(MirInterpreterStatus status);
#endif
