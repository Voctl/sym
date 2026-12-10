/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mir_rewrite.h"
#include "mir_liveness.h"
#include "mir_validate.h"
static char *copy_string(const char *text){
    if (!text)
        return NULL;
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (!copy)
        return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}
static MirAllocatedOperand operand_register(int physical, int vreg, MirValueKind kind){
    MirAllocatedOperand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = MIR_OPERAND_REGISTER;
    operand.physical_register = physical;
    operand.spill_slot = -1;
    operand.virtual_register = vreg;
    operand.value_kind = kind;
    return operand;
}
static MirAllocatedOperand operand_spill(int slot, int vreg, MirValueKind kind){
    MirAllocatedOperand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = MIR_OPERAND_SPILL;
    operand.physical_register = -1;
    operand.spill_slot = slot;
    operand.virtual_register = vreg;
    operand.value_kind = kind;
    return operand;
}
static MirAllocatedOperand operand_none(void){
    MirAllocatedOperand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = MIR_OPERAND_REGISTER;
    operand.physical_register = -1;
    operand.spill_slot = -1;
    operand.virtual_register = -1;
    operand.value_kind = MIR_VALUE_FLOAT;
    return operand;
}
static int is_definition_op(MirOp op){
    switch (op){
    case MIR_CONST_INT:
    case MIR_CONST_FLOAT:
    case MIR_MOV:
    case MIR_LOAD:
    case MIR_NEG:
    case MIR_NOT:
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_POW:
    case MIR_CMP:
    case MIR_AND:
    case MIR_OR:
    case MIR_FTOI:
    case MIR_ITOF:
    case MIR_CALL:
        return 1;
    default:
        return 0;
    }
}
static size_t instruction_use_count(const MirInstruction *instruction){
    switch (instruction->op){
    case MIR_MOV:
    case MIR_STORE:
    case MIR_NEG:
    case MIR_NOT:
    case MIR_FTOI:
    case MIR_ITOF:
    case MIR_BRANCH:
    case MIR_RETURN:
        return 1;
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_POW:
    case MIR_CMP:
    case MIR_AND:
    case MIR_OR:
        return 2;
    case MIR_CALL:
        return instruction->argument_count;
    default:
        return 0;
    }
}
static int instruction_use_at(const MirInstruction *instruction, size_t index){
    switch (instruction->op){
    case MIR_MOV:
    case MIR_STORE:
    case MIR_NEG:
    case MIR_NOT:
    case MIR_FTOI:
    case MIR_ITOF:
    case MIR_BRANCH:
    case MIR_RETURN:
        return instruction->source1;
    case MIR_CALL:
        return instruction->arguments[index];
    default:
        return index == 0 ? instruction->source1 : instruction->source2;
    }
}
static int alloc_op_for(MirOp op){
    switch (op){
    case MIR_CONST_INT: return MIR_ALLOC_CONST_INT;
    case MIR_CONST_FLOAT: return MIR_ALLOC_CONST_FLOAT;
    case MIR_MOV: return MIR_ALLOC_MOV;
    case MIR_LOAD: return MIR_ALLOC_LOAD;
    case MIR_STORE: return MIR_ALLOC_STORE;
    case MIR_NEG: return MIR_ALLOC_NEG;
    case MIR_NOT: return MIR_ALLOC_NOT;
    case MIR_ADD: return MIR_ALLOC_ADD;
    case MIR_SUB: return MIR_ALLOC_SUB;
    case MIR_MUL: return MIR_ALLOC_MUL;
    case MIR_DIV: return MIR_ALLOC_DIV;
    case MIR_POW: return MIR_ALLOC_POW;
    case MIR_CMP: return MIR_ALLOC_CMP;
    case MIR_AND: return MIR_ALLOC_AND;
    case MIR_OR: return MIR_ALLOC_OR;
    case MIR_FTOI: return MIR_ALLOC_FTOI;
    case MIR_ITOF: return MIR_ALLOC_ITOF;
    case MIR_CALL: return MIR_ALLOC_CALL;
    case MIR_JUMP: return MIR_ALLOC_JUMP;
    case MIR_BRANCH: return MIR_ALLOC_BRANCH;
    case MIR_RETURN: return MIR_ALLOC_RETURN;
    default: return -1;
    }
}
static const MirVRegAssignment *find_assignment(const MirFunctionAllocation *function, int vreg){
    size_t low = 0;
    size_t high = function->assignment_count;
    while (low < high){
        size_t mid = low + (high - low) / 2;
        if (function->assignments[mid].vreg == vreg)
            return &function->assignments[mid];
        if (function->assignments[mid].vreg < vreg)
            low = mid + 1;
        else
            high = mid;
    }
    return NULL;
}
static int set_contains(const MirRegisterSet *set, int vreg){
    size_t low = 0;
    size_t high = set->register_count;
    while (low < high){
        size_t mid = low + (high - low) / 2;
        if (set->registers[mid] == vreg)
            return 1;
        if (set->registers[mid] < vreg)
            low = mid + 1;
        else
            high = mid;
    }
    return 0;
}
static int physical_is_excluded(const int *excluded, size_t count, int physical){
    for (size_t i = 0; i < count; i++){
        if (excluded[i] == physical)
            return 1;
    }
    return 0;
}
static int choose_temp(const MirRegisterPool *pool, const MirFunctionAllocation *function, const MirRegisterSet *live_before, const MirRegisterSet *live_after, MirValueKind kind, const int *excluded, size_t excluded_count){
    for (size_t p = 0; p < pool->register_count; p++){
        int physical = pool->registers[p].id;
        if (pool->registers[p].kind != kind)
            continue;
        if (physical_is_excluded(excluded, excluded_count, physical))
            continue;
        int conflict = 0;
        for (size_t a = 0; a < function->assignment_count; a++){
            const MirVRegAssignment *assignment = &function->assignments[a];
            if (assignment->location != MIR_LOCATION_REGISTER || assignment->physical_register != physical)
                continue;
            if (set_contains(live_before, assignment->vreg) || set_contains(live_after, assignment->vreg)){
                conflict = 1;
                break;
            }
        }
        if (!conflict)
            return physical;
    }
    return -1;
}
static MirRewriteStatus append_instruction(MirAllocatedBlock *block, const MirAllocatedInstruction *instruction){
    if (block->instruction_count == SIZE_MAX / sizeof(*block->instructions))
        return MIR_REWRITE_OUT_OF_MEMORY;
    MirAllocatedInstruction *next = realloc(block->instructions, (block->instruction_count + 1) * sizeof(*next));
    if (!next)
        return MIR_REWRITE_OUT_OF_MEMORY;
    block->instructions = next;
    block->instructions[block->instruction_count++] = *instruction;
    return MIR_REWRITE_OK;
}
static void allocated_instruction_dispose(MirAllocatedInstruction *instruction){
    free(instruction->name);
    free(instruction->arguments);
}
typedef struct {
    int vreg;
    int physical;
    int spill_slot;
    MirValueKind kind;
} SourceTemp;
static MirRewriteStatus rewrite_function(const MirFunction *function, const MirFunctionLiveness *live, const MirFunctionAllocation *allocation, const MirRegisterPool *pool, MirAllocatedFunction *out){
    memset(out, 0, sizeof(*out));
    out->id = function->id;
    out->lexical_parent_id = function->lexical_parent_id;
    out->return_kind = function->return_kind;
    out->name = copy_string(function->name);
    if (function->name && !out->name)
        return MIR_REWRITE_OUT_OF_MEMORY;
    MirRewriteStatus status = MIR_REWRITE_OK;
    if (function->parameter_count){
        out->parameters = calloc(function->parameter_count, sizeof(*out->parameters));
        if (!out->parameters)
            return MIR_REWRITE_OUT_OF_MEMORY;
        out->parameter_count = function->parameter_count;
        for (size_t i = 0; i < function->parameter_count && status == MIR_REWRITE_OK; i++){
            MirAllocatedParameter *param = &out->parameters[i];
            const MirVRegAssignment *assignment = find_assignment(allocation, function->parameters[i].vreg);
            if (!assignment){
                status = MIR_REWRITE_INVALID_ALLOCATION;
                break;
            }
            param->vreg = function->parameters[i].vreg;
            param->variable_id = function->parameters[i].variable_id;
            param->kind = function->parameters[i].kind;
            param->name = copy_string(function->parameters[i].name);
            if (function->parameters[i].name && !param->name)
                status = MIR_REWRITE_OUT_OF_MEMORY;
            if (assignment->location == MIR_LOCATION_REGISTER)
                param->location = operand_register(assignment->physical_register, assignment->vreg, assignment->kind);
            else
                param->location = operand_spill(assignment->spill_slot, assignment->vreg, assignment->kind);
        }
        if (status != MIR_REWRITE_OK)
            return status;
    }
    if (function->capture_count){
        out->captures = malloc(function->capture_count * sizeof(*out->captures));
        if (!out->captures)
            return MIR_REWRITE_OUT_OF_MEMORY;
        memcpy(out->captures, function->captures, function->capture_count * sizeof(*out->captures));
        out->capture_count = function->capture_count;
    }
    if (function->slot_count){
        out->slots = calloc(function->slot_count, sizeof(*out->slots));
        if (!out->slots)
            return MIR_REWRITE_OUT_OF_MEMORY;
        out->slot_count = function->slot_count;
        for (size_t i = 0; i < function->slot_count && status == MIR_REWRITE_OK; i++){
            out->slots[i] = function->slots[i];
            out->slots[i].name = copy_string(function->slots[i].name);
            if (function->slots[i].name && !out->slots[i].name)
                status = MIR_REWRITE_OUT_OF_MEMORY;
        }
        if (status != MIR_REWRITE_OK)
            return status;
    }
    if (function->block_count){
        out->blocks = calloc(function->block_count, sizeof(*out->blocks));
        if (!out->blocks)
            return MIR_REWRITE_OUT_OF_MEMORY;
        out->block_count = function->block_count;
    }
    for (size_t b = 0; b < function->block_count && status == MIR_REWRITE_OK; b++){
        const MirBasicBlock *block = &function->blocks[b];
        const MirBlockLiveness *block_live = &live->blocks[b];
        MirAllocatedBlock *out_block = &out->blocks[b];
        out_block->id = block->id;
        out_block->immediate_dominator = block->immediate_dominator;
        out_block->has_return = block->has_return;
        out_block->reachable = block->reachable;
        for (size_t i = 0; i < block->instruction_count && status == MIR_REWRITE_OK; i++){
            const MirInstruction *instruction = &block->instructions[i];
            const MirInstructionLiveness *instruction_live = &block_live->instructions[i];
            int alloc_op = alloc_op_for(instruction->op);
            if (alloc_op < 0){
                status = MIR_REWRITE_INVALID_MIR;
                break;
            }
            size_t use_count = instruction_use_count(instruction);
            SourceTemp *temps = use_count ? calloc(use_count, sizeof(*temps)) : NULL;
            size_t temp_count = 0;
            int *excluded = NULL;
            size_t excluded_count = 0;
            if (use_count && !temps)
                status = MIR_REWRITE_OUT_OF_MEMORY;
            if (status == MIR_REWRITE_OK && use_count){
                excluded = malloc(use_count * sizeof(*excluded));
                if (!excluded)
                    status = MIR_REWRITE_OUT_OF_MEMORY;
            }
            for (size_t u = 0; u < use_count && status == MIR_REWRITE_OK; u++){
                int vreg = instruction_use_at(instruction, u);
                const MirVRegAssignment *assignment = find_assignment(allocation, vreg);
                if (!assignment){
                    status = MIR_REWRITE_INVALID_ALLOCATION;
                    break;
                }
                if (assignment->location == MIR_LOCATION_REGISTER){
                    excluded[excluded_count++] = assignment->physical_register;
                } else {
                    int seen = 0;
                    for (size_t t = 0; t < temp_count; t++){
                        if (temps[t].vreg == vreg)
                            seen = 1;
                    }
                    if (seen)
                        continue;
                    size_t scratch_excluded_count = excluded_count + temp_count;
                    int *scratch_excluded = scratch_excluded_count ? malloc(scratch_excluded_count * sizeof(*scratch_excluded)) : NULL;
                    if (scratch_excluded_count && !scratch_excluded){
                        status = MIR_REWRITE_OUT_OF_MEMORY;
                        break;
                    }
                    for (size_t e = 0; e < excluded_count; e++)
                        scratch_excluded[e] = excluded[e];
                    for (size_t t = 0; t < temp_count; t++)
                        scratch_excluded[excluded_count + t] = temps[t].physical;
                    int physical = choose_temp(pool, allocation, &instruction_live->live_before, &instruction_live->live_after, assignment->kind, scratch_excluded, scratch_excluded_count);
                    free(scratch_excluded);
                    if (physical < 0){
                        status = MIR_REWRITE_NO_TEMP_REGISTER;
                        break;
                    }
                    temps[temp_count].vreg = vreg;
                    temps[temp_count].physical = physical;
                    temps[temp_count].spill_slot = assignment->spill_slot;
                    temps[temp_count].kind = assignment->kind;
                    temp_count++;
                }
            }
            const MirVRegAssignment *dest_assignment = NULL;
            int dest_physical = -1;
            if (status == MIR_REWRITE_OK && is_definition_op(instruction->op)){
                dest_assignment = find_assignment(allocation, instruction->destination);
                if (!dest_assignment)
                    status = MIR_REWRITE_INVALID_ALLOCATION;
                else if (dest_assignment->location == MIR_LOCATION_REGISTER)
                    dest_physical = dest_assignment->physical_register;
                else if (temp_count)
                    dest_physical = temps[0].physical;
                else {
                    dest_physical = choose_temp(pool, allocation, &instruction_live->live_before, &instruction_live->live_after, dest_assignment->kind, excluded, excluded_count);
                    if (dest_physical < 0)
                        status = MIR_REWRITE_NO_TEMP_REGISTER;
                }
            }
            MirAllocatedInstruction rebuilt;
            memset(&rebuilt, 0, sizeof(rebuilt));
            rebuilt.op = (MirAllocOp)alloc_op;
            rebuilt.line = instruction->line;
            rebuilt.column = instruction->column;
            rebuilt.destination = operand_none();
            rebuilt.source1 = operand_none();
            rebuilt.source2 = operand_none();
            rebuilt.int_value = instruction->int_value;
            rebuilt.float_value = instruction->float_value;
            rebuilt.slot_id = instruction->slot_id;
            rebuilt.label_id = instruction->label_id;
            rebuilt.function_id = instruction->function_id;
            rebuilt.binary_op = instruction->binary_op;
            rebuilt.kind = instruction->kind;
            if (status == MIR_REWRITE_OK){
                for (size_t t = 0; t < temp_count && status == MIR_REWRITE_OK; t++){
                    MirAllocatedInstruction reload;
                    memset(&reload, 0, sizeof(reload));
                    reload.op = MIR_ALLOC_RELOAD;
                    reload.line = instruction->line;
                    reload.column = instruction->column;
                    reload.destination = operand_register(temps[t].physical, temps[t].vreg, temps[t].kind);
                    reload.source1 = operand_spill(temps[t].spill_slot, temps[t].vreg, temps[t].kind);
                    reload.source2 = operand_none();
                    reload.slot_id = -1;
                    reload.label_id = -1;
                    reload.function_id = -1;
                    reload.kind = temps[t].kind;
                    status = append_instruction(out_block, &reload);
                }
            }
            if (status == MIR_REWRITE_OK){
                rebuilt.name = copy_string(instruction->name);
                if (instruction->name && !rebuilt.name)
                    status = MIR_REWRITE_OUT_OF_MEMORY;
            }
            if (status == MIR_REWRITE_OK && is_definition_op(instruction->op))
                rebuilt.destination = operand_register(dest_physical, instruction->destination, dest_assignment->kind);
            for (size_t u = 0; u < use_count && status == MIR_REWRITE_OK; u++){
                int vreg = instruction_use_at(instruction, u);
                const MirVRegAssignment *assignment = find_assignment(allocation, vreg);
                MirAllocatedOperand operand;
                if (assignment->location == MIR_LOCATION_REGISTER){
                    operand = operand_register(assignment->physical_register, vreg, assignment->kind);
                } else {
                    int physical = -1;
                    for (size_t t = 0; t < temp_count; t++){
                        if (temps[t].vreg == vreg)
                            physical = temps[t].physical;
                    }
                    operand = operand_register(physical, vreg, assignment->kind);
                }
                if (instruction->op == MIR_CALL){
                    rebuilt.arguments = realloc(rebuilt.arguments, (rebuilt.argument_count + 1) * sizeof(*rebuilt.arguments));
                    if (!rebuilt.arguments){
                        status = MIR_REWRITE_OUT_OF_MEMORY;
                        break;
                    }
                    rebuilt.arguments[rebuilt.argument_count++] = operand;
                } else if (u == 0) {
                    rebuilt.source1 = operand;
                } else {
                    rebuilt.source2 = operand;
                }
            }
            if (status == MIR_REWRITE_OK)
                status = append_instruction(out_block, &rebuilt);
            else
                allocated_instruction_dispose(&rebuilt);
            if (status == MIR_REWRITE_OK && dest_assignment && dest_assignment->location == MIR_LOCATION_SPILL){
                MirAllocatedInstruction store;
                memset(&store, 0, sizeof(store));
                store.op = MIR_ALLOC_SPILL_STORE;
                store.line = instruction->line;
                store.column = instruction->column;
                store.destination = operand_spill(dest_assignment->spill_slot, instruction->destination, dest_assignment->kind);
                store.source1 = operand_register(dest_physical, instruction->destination, dest_assignment->kind);
                store.source2 = operand_none();
                store.slot_id = -1;
                store.label_id = -1;
                store.function_id = -1;
                store.kind = dest_assignment->kind;
                status = append_instruction(out_block, &store);
            }
            free(temps);
            free(excluded);
        }
    }
    if (status != MIR_REWRITE_OK)
        return status;
    size_t position = 0;
    for (size_t b = 0; b < out->block_count; b++){
        MirAllocatedBlock *block = &out->blocks[b];
        block->start_index = position;
        position += block->instruction_count;
        block->end_index = position;
        if (!block->instruction_count)
            return MIR_REWRITE_INVALID_MIR;
        const MirAllocatedInstruction *terminator = &block->instructions[block->instruction_count - 1];
        int successors[2];
        size_t count = 0;
        if (terminator->op == MIR_ALLOC_JUMP){
            successors[count++] = terminator->label_id;
        } else if (terminator->op == MIR_ALLOC_BRANCH){
            successors[count++] = terminator->label_id;
            if ((int)b + 1 != terminator->label_id)
                successors[count++] = (int)b + 1;
        } else if (terminator->op != MIR_ALLOC_RETURN){
            return MIR_REWRITE_INVALID_MIR;
        }
        if (count){
            block->successor_ids = malloc(count * sizeof(*block->successor_ids));
            if (!block->successor_ids)
                return MIR_REWRITE_OUT_OF_MEMORY;
            memcpy(block->successor_ids, successors, count * sizeof(*successors));
            block->successor_count = count;
        }
    }
    for (size_t b = 0; b < out->block_count; b++){
        MirAllocatedBlock *block = &out->blocks[b];
        for (size_t s = 0; s < block->successor_count; s++){
            int target = block->successor_ids[s];
            if (target < 0 || (size_t)target >= out->block_count)
                return MIR_REWRITE_INVALID_MIR;
            MirAllocatedBlock *target_block = &out->blocks[target];
            int *next = realloc(target_block->predecessor_ids, (target_block->predecessor_count + 1) * sizeof(*next));
            if (!next)
                return MIR_REWRITE_OUT_OF_MEMORY;
            target_block->predecessor_ids = next;
            target_block->predecessor_ids[target_block->predecessor_count++] = (int)b;
        }
    }
    return MIR_REWRITE_OK;
}
MirRewriteStatus mir_rewrite_allocate(const MirModule *module, const MirRegisterPool *pool, const MirAllocation *allocation, MirAllocatedModule **out_module){
    if (out_module)
        *out_module = NULL;
    if (!module || !out_module)
        return MIR_REWRITE_INVALID_MODULE;
    MirAllocStatus validated = mir_allocation_validate(module, pool, allocation);
    if (validated == MIR_ALLOC_OUT_OF_MEMORY)
        return MIR_REWRITE_OUT_OF_MEMORY;
    if (validated == MIR_ALLOC_INVALID_POOL)
        return MIR_REWRITE_INVALID_POOL;
    if (validated == MIR_ALLOC_INVALID_MODULE)
        return MIR_REWRITE_INVALID_MODULE;
    if (validated == MIR_ALLOC_INVALID_ALLOCATION)
        return MIR_REWRITE_INVALID_ALLOCATION;
    if (validated != MIR_ALLOC_OK)
        return MIR_REWRITE_INVALID_MIR;
    MirLiveness *live = NULL;
    MirLivenessStatus live_status = mir_liveness_analyze(module, &live);
    if (live_status == MIR_LIVENESS_OUT_OF_MEMORY)
        return MIR_REWRITE_OUT_OF_MEMORY;
    if (live_status != MIR_LIVENESS_OK){
        mir_liveness_free(live);
        return MIR_REWRITE_INVALID_MIR;
    }
    MirAllocatedModule *result = calloc(1, sizeof(*result));
    if (!result){
        mir_liveness_free(live);
        return MIR_REWRITE_OUT_OF_MEMORY;
    }
    if (module->function_count){
        result->functions = calloc(module->function_count, sizeof(*result->functions));
        if (!result->functions){
            free(result);
            mir_liveness_free(live);
            return MIR_REWRITE_OUT_OF_MEMORY;
        }
        result->function_count = module->function_count;
    }
    for (size_t i = 0; i < module->function_count; i++){
        MirRewriteStatus status = rewrite_function(&module->functions[i], &live->functions[i], &allocation->functions[i], pool, result->functions + i);
        if (status != MIR_REWRITE_OK){
            mir_allocated_free(result);
            mir_liveness_free(live);
            return status;
        }
    }
    mir_liveness_free(live);
    *out_module = result;
    return MIR_REWRITE_OK;
}
void mir_allocated_free(MirAllocatedModule *module){
    if (!module)
        return;
    if (module->functions){
        for (size_t f = 0; f < module->function_count; f++){
            MirAllocatedFunction *function = &module->functions[f];
            free(function->name);
            if (function->parameters){
                for (size_t i = 0; i < function->parameter_count; i++)
                    free(function->parameters[i].name);
                free(function->parameters);
            }
            free(function->captures);
            if (function->slots){
                for (size_t i = 0; i < function->slot_count; i++)
                    free(function->slots[i].name);
                free(function->slots);
            }
            if (function->blocks){
                for (size_t b = 0; b < function->block_count; b++){
                    MirAllocatedBlock *block = &function->blocks[b];
                    for (size_t i = 0; i < block->instruction_count; i++)
                        allocated_instruction_dispose(&block->instructions[i]);
                    free(block->instructions);
                    free(block->successor_ids);
                    free(block->predecessor_ids);
                }
                free(function->blocks);
            }
        }
        free(module->functions);
    }
    free(module);
}
const char *mir_rewrite_status_string(MirRewriteStatus status){
    switch (status){
    case MIR_REWRITE_OK: return "ok";
    case MIR_REWRITE_INVALID_MODULE: return "invalid module";
    case MIR_REWRITE_INVALID_POOL: return "invalid pool";
    case MIR_REWRITE_INVALID_MIR: return "invalid MIR";
    case MIR_REWRITE_INVALID_ALLOCATION: return "invalid allocation";
    case MIR_REWRITE_NO_TEMP_REGISTER: return "no temporary register";
    case MIR_REWRITE_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
