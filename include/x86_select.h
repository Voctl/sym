/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef X86_SELECT_H
#define X86_SELECT_H
#include <stddef.h>
#include "mir_rewrite.h"
#include "x86_mir.h"
#include "x86_target.h"
/*
 * Instruction selection from allocated MIR to x86-64 Machine IR. The
 * pool handed in must already use X86Reg ids (see x86_resolve_pool).
 * Selection is deterministic and never invents registers outside the
 * declared pool: scratch registers for spill reloads and for
 * sequences that need a spare register are taken from pool registers
 * that do not occur anywhere in the function being selected.
 * Calls are emitted as metadata only; the System V argument and
 * return register moves are left to the ABI lowering stage.
 */
typedef enum {
    X86_SELECT_OK,
    X86_SELECT_INVALID_MODULE,
    X86_SELECT_INVALID_POOL,
    X86_SELECT_INVALID_OPERAND,
    X86_SELECT_UNSUPPORTED_OPERATION,
    X86_SELECT_IMPLICIT_REGISTER_CONFLICT,
    X86_SELECT_NO_TEMP_REGISTER,
    X86_SELECT_OUT_OF_MEMORY
} X86SelectStatus;
X86SelectStatus x86_select_module(const MirAllocatedModule *input, const MirRegisterPool *pool, X86MachineModule **out_module);
const char *x86_select_status_string(X86SelectStatus status);
#endif
