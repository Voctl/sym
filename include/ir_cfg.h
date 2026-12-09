/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef IR_CFG_H
#define IR_CFG_H
#include <stddef.h>
#include "ir.h"
typedef enum {
    IR_CFG_OK,
    IR_CFG_INVALID_MODULE,
    IR_CFG_INVALID_IR,
    IR_CFG_OUT_OF_MEMORY
} IrCfgStatus;
typedef struct {
    int id;
    size_t start_index;
    size_t end_index;
    int *successor_ids;
    size_t successor_count;
    int *predecessor_ids;
    size_t predecessor_count;
    int immediate_dominator;
    int has_return;
    int reachable;
} IrBasicBlock;
typedef struct {
    int header_block;
    int *block_ids;
    size_t block_count;
} IrNaturalLoop;
typedef struct {
    int function_id;
    int entry_block;
    IrBasicBlock *blocks;
    size_t block_count;
    IrNaturalLoop *loops;
    size_t loop_count;
} IrCfgFunction;
typedef struct {
    IrCfgFunction *functions;
    size_t function_count;
} IrCfg;
IrCfgStatus ir_cfg_build(const IrModule *module, IrCfg **result);
void ir_cfg_free(IrCfg *cfg);
const IrCfgFunction *ir_cfg_find_function(const IrCfg *cfg, int function_id);
const IrBasicBlock *ir_cfg_find_block(const IrCfgFunction *function, int block_id);
int ir_cfg_is_reachable(const IrCfg *cfg, int function_id, int block_id);
const char *ir_cfg_status_string(IrCfgStatus status);
#endif
