/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef X86_TARGET_H
#define X86_TARGET_H
#include <stddef.h>
#include "mir.h"
#include "mir_alloc.h"
/*
 * x86-64 System V AMD64 target descriptions: architectural registers,
 * their classes and calling-convention properties, and the mapping
 * from abstract allocation pool ids to physical registers. Nothing in
 * this header emits code; it only describes the target.
 */
typedef enum {
    X86_REG_NONE = -1,
    X86_RAX = 0,
    X86_RCX,
    X86_RDX,
    X86_RBX,
    X86_RSP,
    X86_RBP,
    X86_RSI,
    X86_RDI,
    X86_R8,
    X86_R9,
    X86_R10,
    X86_R11,
    X86_R12,
    X86_R13,
    X86_R14,
    X86_R15,
    X86_XMM0,
    X86_XMM1,
    X86_XMM2,
    X86_XMM3,
    X86_XMM4,
    X86_XMM5,
    X86_XMM6,
    X86_XMM7,
    X86_XMM8,
    X86_XMM9,
    X86_XMM10,
    X86_XMM11,
    X86_XMM12,
    X86_XMM13,
    X86_XMM14,
    X86_XMM15,
    X86_REGISTER_COUNT
} X86Reg;
typedef enum {
    X86_CLASS_GP,
    X86_CLASS_XMM
} X86RegisterClass;
typedef struct {
    X86Reg id;
    const char *name;
    X86RegisterClass reg_class;
    int width_bits;
    int encoding;
    int caller_saved;
    int callee_saved;
    int reserved;
    int argument_index;
} X86RegisterInfo;
typedef enum {
    X86_TARGET_OK,
    X86_TARGET_INVALID_MAP,
    X86_TARGET_INVALID_REGISTER,
    X86_TARGET_RESERVED_REGISTER,
    X86_TARGET_CLASS_MISMATCH,
    X86_TARGET_DUPLICATE_MAPPING,
    X86_TARGET_MISSING_MAPPING,
    X86_TARGET_OUT_OF_MEMORY
} X86TargetStatus;
typedef struct {
    int abstract_id;
    X86Reg physical;
    int width_bits;
} X86RegisterMapping;
typedef struct {
    const X86RegisterMapping *mappings;
    size_t mapping_count;
} X86RegisterMap;
const X86RegisterInfo *x86_register_info(X86Reg reg);
const char *x86_register_name(X86Reg reg, int width_bits);
int x86_register_is_valid(X86Reg reg);
int x86_class_for_kind(MirValueKind kind);
/*
 * Resolves an abstract allocation pool through a register map into a
 * pool whose ids are X86Reg values, ready to hand to mir_allocate.
 * out_registers must have room for pool->register_count entries and
 * stays owned by the caller; out_pool points into it. Every abstract
 * id must be mapped exactly once, no two abstracts may map to the
 * same physical register, reserved registers are rejected, and the
 * register class and width must match the abstract entry's kind.
 */
X86TargetStatus x86_resolve_pool(const MirRegisterPool *pool, const X86RegisterMap *map, MirPhysicalRegister *out_registers, MirRegisterPool *out_pool);
X86TargetStatus x86_physical_for_abstract(const X86RegisterMap *map, int abstract_id, X86Reg *out_register);
/*
 * Builds a default mapping for an abstract pool in a fixed order:
 * integer classes take RCX, RSI, RDI, R8, R9, R11, RBX, R12-R15 (R10 is
 * reserved as the static-link register) and
 * floating classes take XMM1-XMM15. RAX, RDX and XMM0 stay out of the
 * default mapping because instruction selection uses them implicitly
 * (division, returns), and RSP/RBP are reserved. out_mappings must
 * have room for pool->register_count entries.
 */
X86TargetStatus x86_default_mapping(const MirRegisterPool *pool, X86RegisterMapping *out_mappings, X86RegisterMap *out_map);
const char *x86_target_status_string(X86TargetStatus status);
#endif
