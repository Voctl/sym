/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef MIR_LIVENESS_H
#define MIR_LIVENESS_H
#include <stddef.h>
#include <stdint.h>
#include "mir.h"
/*
 * Control-flow-aware liveness analysis over virtual registers. The
 * module is validated first and never modified. Register sets are
 * sorted arrays of virtual register ids, so results are deterministic.
 * Unreachable blocks keep their syntactic USE/DEF sets but have empty
 * LIVE_IN/LIVE_OUT and instruction sets. The caller owns the result
 * and releases it with mir_liveness_free.
 */
typedef enum {
    MIR_LIVENESS_OK,
    MIR_LIVENESS_INVALID_MODULE,
    MIR_LIVENESS_INVALID_MIR,
    MIR_LIVENESS_OUT_OF_MEMORY
} MirLivenessStatus;
typedef struct {
    int *registers;
    size_t register_count;
} MirRegisterSet;
typedef struct {
    MirRegisterSet live_before;
    MirRegisterSet live_after;
} MirInstructionLiveness;
typedef struct {
    int block_id;
    MirRegisterSet use;
    MirRegisterSet def;
    MirRegisterSet live_in;
    MirRegisterSet live_out;
    MirInstructionLiveness *instructions;
    size_t instruction_count;
} MirBlockLiveness;
/*
 * A maximal run of linearized instruction positions (start inclusive,
 * end exclusive) during which a register is live inside one block.
 * Control flow can split a register's live range into several
 * segments with holes between them; segments are not merged.
 */
typedef struct {
    size_t start;
    size_t end;
} MirLiveSegment;
typedef struct {
    int vreg;
    int has_definition;
    int64_t first_definition;
    int has_use;
    int64_t last_use;
    MirLiveSegment *segments;
    size_t segment_count;
} MirRegisterLiveness;
typedef struct {
    int function_id;
    MirRegisterLiveness *registers;
    size_t register_count;
    MirBlockLiveness *blocks;
    size_t block_count;
} MirFunctionLiveness;
typedef struct {
    MirFunctionLiveness *functions;
    size_t function_count;
} MirLiveness;
MirLivenessStatus mir_liveness_analyze(const MirModule *module, MirLiveness **out_result);
void mir_liveness_free(MirLiveness *result);
const char *mir_liveness_status_string(MirLivenessStatus status);
#endif
