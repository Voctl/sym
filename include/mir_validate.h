/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef MIR_VALIDATE_H
#define MIR_VALIDATE_H
#include "mir.h"
typedef enum {
    MIR_VALID_OK,
    MIR_VALID_INVALID_MODULE,
    MIR_VALID_INVALID_FUNCTION,
    MIR_VALID_INVALID_BLOCK,
    MIR_VALID_INVALID_INSTRUCTION,
    MIR_VALID_UNDEFINED_REGISTER,
    MIR_VALID_UNDEFINED_SLOT,
    MIR_VALID_UNDEFINED_LABEL,
    MIR_VALID_INVALID_CALL,
    MIR_VALID_INVALID_KIND,
    MIR_VALID_INVALID_RETURN,
    MIR_VALID_OUT_OF_MEMORY
} MirValidateStatus;
MirValidateStatus mir_validate(const MirModule *module);
const char *mir_validate_status_string(MirValidateStatus status);
#endif
