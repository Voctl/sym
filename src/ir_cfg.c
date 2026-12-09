/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ir_cfg.h"
#include "ir_validate.h"
static void block_free(IrBasicBlock *block){
    free(block->successor_ids);
    free(block->predecessor_ids);
}
static void function_free(IrCfgFunction *function){
    for (size_t i = 0; i < function->block_count; i++)
        block_free(&function->blocks[i]);
    free(function->blocks);
    for (size_t i = 0; i < function->loop_count; i++)
        free(function->loops[i].block_ids);
    free(function->loops);
}
void ir_cfg_free(IrCfg *cfg){
    if (!cfg)
        return;
    for (size_t i = 0; i < cfg->function_count; i++)
        function_free(&cfg->functions[i]);
    free(cfg->functions);
    free(cfg);
}
static IrCfgStatus append_id(int **ids, size_t *count, size_t *capacity, int id){
    if (*count == *capacity){
        size_t next_capacity = *capacity ? *capacity * 2 : 4;
        if (next_capacity < *capacity || next_capacity > SIZE_MAX / sizeof(**ids))
            return IR_CFG_OUT_OF_MEMORY;
        int *next = realloc(*ids, next_capacity * sizeof(**ids));
        if (!next)
            return IR_CFG_OUT_OF_MEMORY;
        *ids = next;
        *capacity = next_capacity;
    }
    (*ids)[(*count)++] = id;
    return IR_CFG_OK;
}
static int block_for_start(const size_t *starts, size_t count, size_t instruction_index){
    int result = -1;
    for (size_t i = 0; i < count; i++){
        if (starts[i] <= instruction_index)
            result = (int)i;
        else
            break;
    }
    return result;
}
static int label_block(const IrFunction *function, const size_t *starts, size_t block_count, int label){
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_LABEL && function->instructions[i].label == label)
            return block_for_start(starts, block_count, i);
    }
    return -1;
}
static IrCfgStatus compute_dominators(IrCfgFunction *function){
    size_t count = function->block_count;
    if (!count)
        return IR_CFG_OK;
    size_t words = (count + 63) / 64;
    if (count > SIZE_MAX / (words * sizeof(unsigned long long)))
        return IR_CFG_OUT_OF_MEMORY;
    unsigned long long *dom = malloc(count * words * sizeof(*dom));
    unsigned long long *scratch = malloc(words * sizeof(*scratch));
    if (!dom || !scratch){
        free(dom);
        free(scratch);
        return IR_CFG_OUT_OF_MEMORY;
    }
    memset(dom, 0xFF, count * words * sizeof(*dom));
    memset(dom, 0, words * sizeof(*dom));
    dom[0] = 1ULL;
    int changed = 1;
    while (changed){
        changed = 0;
        for (size_t i = 1; i < count; i++){
            IrBasicBlock *block = &function->blocks[i];
            if (!block->reachable)
                continue;
            memset(scratch, 0xFF, words * sizeof(*scratch));
            int first = 1;
            for (size_t p = 0; p < block->predecessor_count; p++){
                int pred = block->predecessor_ids[p];
                if (pred < 0 || !function->blocks[pred].reachable)
                    continue;
                for (size_t w = 0; w < words; w++){
                    if (first)
                        scratch[w] = dom[(size_t)pred * words + w];
                    else
                        scratch[w] &= dom[(size_t)pred * words + w];
                }
                first = 0;
            }
            if (first)
                memset(scratch, 0, words * sizeof(*scratch));
            scratch[i / 64] |= 1ULL << (i % 64);
            if (memcmp(scratch, &dom[i * words], words * sizeof(*scratch)) != 0){
                memcpy(&dom[i * words], scratch, words * sizeof(*scratch));
                changed = 1;
            }
        }
    }
    for (size_t i = 1; i < count; i++){
        IrBasicBlock *block = &function->blocks[i];
        if (!block->reachable)
            continue;
        int best = -1;
        size_t best_size = 0;
        for (size_t d = 0; d < count; d++){
            if (d == i || !((dom[i * words + d / 64] >> (d % 64)) & 1ULL))
                continue;
            size_t size = 0;
            for (size_t w = 0; w < words; w++){
                unsigned long long value = dom[d * words + w];
                while (value){
                    value &= value - 1;
                    size++;
                }
            }
            if (best < 0 || size > best_size){
                best = (int)d;
                best_size = size;
            }
        }
        block->immediate_dominator = best;
    }
    free(scratch);
    free(dom);
    return IR_CFG_OK;
}
static int dominates_block(const IrCfgFunction *function, int dominator, int block){
    for (int current = block; current >= 0; current = function->blocks[current].immediate_dominator){
        if (current == dominator)
            return 1;
        if (current == function->entry_block)
            break;
    }
    return 0;
}
static IrCfgStatus compute_natural_loops(IrCfgFunction *function){
    size_t count = function->block_count;
    if (!count)
        return IR_CFG_OK;
    unsigned char *is_header = calloc(count, sizeof(*is_header));
    unsigned char *in_loop = NULL;
    size_t *stack = NULL;
    IrCfgStatus status = IR_CFG_OK;
    if (!is_header)
        return IR_CFG_OUT_OF_MEMORY;
    for (size_t u = 0; u < count; u++){
        if (!function->blocks[u].reachable)
            continue;
        for (size_t s = 0; s < function->blocks[u].successor_count; s++){
            int v = function->blocks[u].successor_ids[s];
            if (v >= 0 && function->blocks[v].reachable && dominates_block(function, v, (int)u))
                is_header[v] = 1;
        }
    }
    for (size_t header = 0; header < count && status == IR_CFG_OK; header++){
        if (!is_header[header])
            continue;
        in_loop = calloc(count, sizeof(*in_loop));
        stack = malloc(count * sizeof(*stack));
        if (!in_loop || !stack){
            status = IR_CFG_OUT_OF_MEMORY;
            break;
        }
        size_t depth = 0;
        in_loop[header] = 1;
        for (size_t u = 0; u < count; u++){
            int has_back_edge = 0;
            for (size_t s = 0; s < function->blocks[u].successor_count; s++){
                if (function->blocks[u].successor_ids[s] == (int)header)
                    has_back_edge = 1;
            }
            if (has_back_edge && function->blocks[u].reachable && !in_loop[u]){
                in_loop[u] = 1;
                stack[depth++] = u;
            }
        }
        while (depth){
            size_t current = stack[--depth];
            for (size_t p = 0; p < function->blocks[current].predecessor_count; p++){
                int pred = function->blocks[current].predecessor_ids[p];
                if (pred >= 0 && function->blocks[pred].reachable && !in_loop[pred]){
                    in_loop[pred] = 1;
                    stack[depth++] = (size_t)pred;
                }
            }
        }
        size_t loop_size = 0;
        for (size_t i = 0; i < count; i++){
            if (in_loop[i])
                loop_size++;
        }
        IrNaturalLoop *loops = realloc(function->loops, (function->loop_count + 1) * sizeof(*loops));
        if (!loops){
            status = IR_CFG_OUT_OF_MEMORY;
            break;
        }
        function->loops = loops;
        IrNaturalLoop *loop = &loops[function->loop_count];
        memset(loop, 0, sizeof(*loop));
        loop->header_block = (int)header;
        loop->block_ids = malloc(loop_size * sizeof(*loop->block_ids));
        if (!loop->block_ids){
            status = IR_CFG_OUT_OF_MEMORY;
            break;
        }
        size_t next = 0;
        for (size_t i = 0; i < count; i++){
            if (in_loop[i])
                loop->block_ids[next++] = (int)i;
        }
        loop->block_count = loop_size;
        function->loop_count++;
        free(in_loop);
        in_loop = NULL;
        free(stack);
        stack = NULL;
    }
    free(stack);
    free(in_loop);
    free(is_header);
    return status;
}
static IrCfgStatus build_function_cfg(const IrFunction *function, IrCfgFunction *out){
    memset(out, 0, sizeof(*out));
    out->function_id = function->id;
    out->entry_block = -1;
    size_t count = function->instruction_count;
    unsigned char *is_leader = NULL;
    size_t *starts = NULL;
    size_t *pred_capacities = NULL;
    size_t *stack = NULL;
    IrCfgStatus status = IR_CFG_OUT_OF_MEMORY;
    if (!count)
        return IR_CFG_INVALID_IR;
    if (count > SIZE_MAX / sizeof(*is_leader))
        return IR_CFG_OUT_OF_MEMORY;
    is_leader = calloc(count, sizeof(*is_leader));
    if (!is_leader)
        return IR_CFG_OUT_OF_MEMORY;
    is_leader[0] = 1;
    for (size_t i = 0; i < count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if (instruction->op == IR_LABEL)
            is_leader[i] = 1;
        if ((instruction->op == IR_JUMP || instruction->op == IR_BRANCH || instruction->op == IR_RETURN) && i + 1 < count)
            is_leader[i + 1] = 1;
    }
    size_t block_count = 0;
    for (size_t i = 0; i < count; i++){
        if (is_leader[i])
            block_count++;
    }
    if (block_count > SIZE_MAX / sizeof(*starts))
        goto done;
    starts = malloc(block_count * sizeof(*starts));
    out->blocks = calloc(block_count, sizeof(*out->blocks));
    if (!starts || !out->blocks)
        goto done;
    out->block_count = block_count;
    out->entry_block = 0;
    size_t next = 0;
    for (size_t i = 0; i < count; i++){
        if (is_leader[i])
            starts[next++] = i;
    }
    pred_capacities = calloc(block_count, sizeof(*pred_capacities));
    if (!pred_capacities)
        goto done;
    status = IR_CFG_OK;
    for (size_t b = 0; b < block_count; b++){
        IrBasicBlock *block = &out->blocks[b];
        block->id = (int)b;
        block->start_index = starts[b];
        block->end_index = b + 1 < block_count ? starts[b + 1] : count;
        block->immediate_dominator = -1;
        for (size_t i = block->start_index; i < block->end_index; i++){
            if (function->instructions[i].op == IR_RETURN)
                block->has_return = 1;
        }
        const IrInstruction *terminator = &function->instructions[block->end_index - 1];
        size_t successor_capacity = 0;
        if (terminator->op == IR_RETURN){
            continue;
        } else if (terminator->op == IR_JUMP || terminator->op == IR_BRANCH){
            int target = label_block(function, starts, block_count, terminator->label);
            if (target < 0){
                status = IR_CFG_INVALID_IR;
                break;
            }
            status = append_id(&block->successor_ids, &block->successor_count, &successor_capacity, target);
            if (status != IR_CFG_OK)
                break;
            if (terminator->op == IR_BRANCH && b + 1 < block_count && (int)b + 1 != target)
                status = append_id(&block->successor_ids, &block->successor_count, &successor_capacity, (int)b + 1);
            if (status != IR_CFG_OK)
                break;
        } else if (b + 1 < block_count){
            status = append_id(&block->successor_ids, &block->successor_count, &successor_capacity, (int)b + 1);
            if (status != IR_CFG_OK)
                break;
        }
    }
    for (size_t b = 0; status == IR_CFG_OK && b < block_count; b++){
        for (size_t s = 0; s < out->blocks[b].successor_count; s++){
            int target = out->blocks[b].successor_ids[s];
            status = append_id(&out->blocks[target].predecessor_ids, &out->blocks[target].predecessor_count, &pred_capacities[target], (int)b);
            if (status != IR_CFG_OK)
                break;
        }
    }
    if (status == IR_CFG_OK){
        if (block_count > SIZE_MAX / sizeof(*stack)){
            status = IR_CFG_OUT_OF_MEMORY;
        } else {
            stack = malloc(block_count * sizeof(*stack));
            unsigned char *reachable = calloc(block_count, sizeof(*reachable));
            if (!stack || !reachable){
                free(reachable);
                status = IR_CFG_OUT_OF_MEMORY;
            } else {
                size_t depth = 0;
                stack[depth++] = 0;
                reachable[0] = 1;
                while (depth){
                    size_t current = stack[--depth];
                    IrBasicBlock *block = &out->blocks[current];
                    block->reachable = 1;
                    for (size_t s = 0; s < block->successor_count; s++){
                        size_t target = (size_t)block->successor_ids[s];
                        if (!reachable[target]){
                            reachable[target] = 1;
                            stack[depth++] = target;
                        }
                    }
                }
                free(reachable);
            }
        }
    }
    if (status == IR_CFG_OK)
        status = compute_dominators(out);
    if (status == IR_CFG_OK)
        status = compute_natural_loops(out);
done:
    free(stack);
    free(pred_capacities);
    free(starts);
    free(is_leader);
    if (status != IR_CFG_OK)
        function_free(out);
    return status;
}
IrCfgStatus ir_cfg_build(const IrModule *module, IrCfg **result){
    if (result)
        *result = NULL;
    if (!module || !result)
        return IR_CFG_INVALID_MODULE;
    IrValidateStatus validated = ir_validate(module);
    if (validated == IR_VALID_OUT_OF_MEMORY)
        return IR_CFG_OUT_OF_MEMORY;
    if (validated != IR_VALID_OK)
        return IR_CFG_INVALID_IR;
    IrCfg *cfg = calloc(1, sizeof(*cfg));
    if (!cfg)
        return IR_CFG_OUT_OF_MEMORY;
    if (module->function_count){
        if (module->function_count > SIZE_MAX / sizeof(*cfg->functions)){
            free(cfg);
            return IR_CFG_OUT_OF_MEMORY;
        }
        cfg->functions = calloc(module->function_count, sizeof(*cfg->functions));
        if (!cfg->functions){
            free(cfg);
            return IR_CFG_OUT_OF_MEMORY;
        }
        cfg->function_count = module->function_count;
    }
    for (size_t i = 0; i < module->function_count; i++){
        IrCfgStatus status = build_function_cfg(&module->functions[i], &cfg->functions[i]);
        if (status != IR_CFG_OK){
            ir_cfg_free(cfg);
            return status;
        }
    }
    *result = cfg;
    return IR_CFG_OK;
}
const IrCfgFunction *ir_cfg_find_function(const IrCfg *cfg, int function_id){
    if (!cfg)
        return NULL;
    for (size_t i = 0; i < cfg->function_count; i++){
        if (cfg->functions[i].function_id == function_id)
            return &cfg->functions[i];
    }
    return NULL;
}
const IrBasicBlock *ir_cfg_find_block(const IrCfgFunction *function, int block_id){
    if (!function || block_id < 0 || (size_t)block_id >= function->block_count)
        return NULL;
    return &function->blocks[block_id];
}
int ir_cfg_is_reachable(const IrCfg *cfg, int function_id, int block_id){
    const IrCfgFunction *function = ir_cfg_find_function(cfg, function_id);
    const IrBasicBlock *block = ir_cfg_find_block(function, block_id);
    return block ? block->reachable : -1;
}
const char *ir_cfg_status_string(IrCfgStatus status){
    switch (status){
    case IR_CFG_OK: return "ok";
    case IR_CFG_INVALID_MODULE: return "invalid module";
    case IR_CFG_INVALID_IR: return "invalid IR";
    case IR_CFG_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
