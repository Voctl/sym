/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef MIR_H
#define MIR_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "ast.h"
/*
 * Machine-independent IR (MIR): explicit basic blocks, virtual registers,
 * local stack slots, and typed arithmetic. See docs/mir.md.
 * Value kinds are carried per virtual register at definition sites;
 * all values produced by lowering sym IR are floating point.
 */
typedef enum {
    MIR_VALUE_INT,
    MIR_VALUE_FLOAT
} MirValueKind;
typedef enum {
    MIR_CONST_INT,
    MIR_CONST_FLOAT,
    MIR_MOV,
    MIR_LOAD,
    MIR_STORE,
    MIR_NEG,
    MIR_NOT,
    MIR_ADD,
    MIR_SUB,
    MIR_MUL,
    MIR_DIV,
    MIR_POW,
    MIR_CMP,
    MIR_AND,
    MIR_OR,
    MIR_FTOI,
    MIR_ITOF,
    MIR_CALL,
    MIR_JUMP,
    MIR_BRANCH,
    MIR_RETURN
} MirOp;
typedef struct {
    MirOp op;
    size_t line;
    size_t column;
    int destination;
    int source1;
    int source2;
    int64_t int_value;
    double float_value;
    int slot_id;
    int label_id;
    int function_id;
    char *name;
    BinaryOp binary_op;
    MirValueKind kind;
    int *arguments;
    size_t argument_count;
} MirInstruction;
typedef struct {
    int id;
    size_t start_index;
    size_t end_index;
    MirInstruction *instructions;
    size_t instruction_count;
    int *successor_ids;
    size_t successor_count;
    int *predecessor_ids;
    size_t predecessor_count;
    int immediate_dominator;
    int has_return;
    int reachable;
} MirBasicBlock;
typedef struct {
    int slot_id;
    int variable_id;
    char *name;
    MirValueKind kind;
} MirLocalSlot;
typedef struct {
    int slot_id;
    int function_id;
    int variable_id;
} MirCapture;
typedef struct {
    char *name;
    int vreg;
    int variable_id;
    MirValueKind kind;
} MirParameter;
typedef struct {
    int id;
    int lexical_parent_id;
    char *name;
    MirParameter *parameters;
    size_t parameter_count;
    MirCapture *captures;
    size_t capture_count;
    MirLocalSlot *slots;
    size_t slot_count;
    MirBasicBlock *blocks;
    size_t block_count;
    MirValueKind return_kind;
} MirFunction;
typedef struct {
    MirFunction *functions;
    size_t function_count;
} MirModule;
void mir_module_free(MirModule *module);
void mir_print(FILE *stream, const MirModule *module);
#endif
