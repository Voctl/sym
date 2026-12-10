/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef X86_FRAME_H
#define X86_FRAME_H
#include <stddef.h>
#include <stdint.h>
#include "x86_mir.h"
#include "x86_target.h"
/*
 * Stack frame layout for x86-64 machine functions. Slots live below
 * the saved rbp and saved callee-saved registers, addressed RBP-
 * relative with no red-zone use. Every slot gets a unique,
 * non-overlapping offset; the frame size keeps rsp 16-byte aligned
 * at call sites. Layout is metadata only until x86_frame_apply
 * materializes prologue and epilogue instructions into the machine
 * IR. The original MIR and allocated MIR are never touched.
 */
typedef enum {
    X86_FRAME_OK,
    X86_FRAME_INVALID_MODULE,
    X86_FRAME_INVALID_MIR,
    X86_FRAME_INVALID_FRAME,
    X86_FRAME_OVERFLOW,
    X86_FRAME_OUT_OF_MEMORY
} X86FrameStatus;
typedef struct {
    int slot_kind;
    int slot_id;
    int width_bytes;
    int alignment;
    MirValueKind value_kind;
} X86FrameSlotInput;
X86FrameStatus x86_frame_layout(int function_id, const X86FrameSlotInput *slots, size_t slot_count, const X86Reg *saved_registers, size_t saved_count, int stack_alignment, X86StackFrame **out_frame);
X86FrameStatus x86_frame_apply(X86MachineModule *module);
X86FrameStatus x86_frame_validate(const X86MachineModule *module);
const char *x86_frame_status_string(X86FrameStatus status);
#endif
