/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef X86_EMIT_H
#define X86_EMIT_H
#include <stddef.h>
#include <stdint.h>
#include "x86_mir.h"
/*
 * x86-64 machine-code emitter for validated Machine IR. Produces a
 * real byte buffer plus relocation records and a constant pool; it
 * never emits assembly text and never guesses an encoding it cannot
 * verify. Internal branches and calls are resolved during layout;
 * external helper calls and constant-pool references are recorded as
 * relocations for a later link stage. Original MIR is untouched.
 */
typedef enum {
    X86_EMIT_OK,
    X86_EMIT_INVALID_MODULE,
    X86_EMIT_INVALID_INSTRUCTION,
    X86_EMIT_INVALID_OPERAND,
    X86_EMIT_OVERFLOW,
    X86_EMIT_OUT_OF_MEMORY
} X86EmitStatus;
typedef enum {
    X86_RELOC_CALL_PC32 = 1,
    X86_RELOC_CONST_PC32 = 2,
    X86_RELOC_FUNC_PC32 = 3,
    X86_RELOC_STR_PC32 = 4
} X86RelocationType;
typedef struct {
    int type;
    size_t offset;
    int function_id;
    char *symbol;
    size_t constant_index;
} X86Relocation;
typedef struct {
    int function_id;
    size_t offset;
    size_t size;
} X86EmittedFunction;
typedef struct {
    uint8_t *data;
    size_t length;
    size_t capacity;
    X86Relocation *relocations;
    size_t relocation_count;
    uint64_t *constants;
    size_t *constant_offsets;
    size_t constant_count;
    size_t constant_pool_size;
    unsigned char *string_bytes;
    size_t *string_offsets;
    size_t string_bytes_size;
    size_t string_count;
    X86EmittedFunction *functions;
    size_t function_count;
} X86EmittedModule;
X86EmitStatus x86_emit_module(const X86MachineModule *module, X86EmittedModule **out_module);
void x86_emitted_free(X86EmittedModule *module);
const char *x86_emit_status_string(X86EmitStatus status);
#endif
