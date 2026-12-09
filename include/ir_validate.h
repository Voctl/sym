/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_VALIDATE_H
#define IR_VALIDATE_H
#include "ir.h"
typedef enum {
    IR_VALID_OK,
    IR_VALID_INVALID_MODULE,
    IR_VALID_INVALID_FUNCTION,
    IR_VALID_INVALID_INSTRUCTION,
    IR_VALID_UNDEFINED_TEMPORARY,
    IR_VALID_DUPLICATE_LABEL,
    IR_VALID_UNDEFINED_LABEL,
    IR_VALID_INVALID_CALL,
    IR_VALID_INVALID_RESULT_SLOT,
    IR_VALID_INVALID_RETURN,
    IR_VALID_OUT_OF_MEMORY,
    IR_VALID_UNDEFINED_VARIABLE
} IrValidateStatus;
typedef struct {
    IrValidateStatus status;
    size_t function_index;
    size_t instruction_index;
    size_t line;
    size_t column;
} IrValidateDiagnostic;
IrValidateStatus ir_validate(const IrModule *module);
IrValidateStatus ir_validate_diag(const IrModule *module, IrValidateDiagnostic *diagnostic);
const char *ir_validate_status_string(IrValidateStatus status);
#endif
