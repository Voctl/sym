/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mir_validate.h"
#include "eval.h"
static int kind_valid(MirValueKind kind){
    return kind == MIR_VALUE_INT || kind == MIR_VALUE_FLOAT || kind == MIR_VALUE_BOOL;
}
static const MirFunction *find_by_id(const MirModule *module, int id){
    for (size_t i = 0; i < module->function_count; i++){
        if (module->functions[i].id == id)
            return &module->functions[i];
    }
    return NULL;
}
static const MirLocalSlot *find_slot(const MirFunction *function, int slot_id){
    for (size_t i = 0; i < function->slot_count; i++){
        if (function->slots[i].slot_id == slot_id)
            return &function->slots[i];
    }
    return NULL;
}
static int is_terminator(MirOp op){
    return op == MIR_JUMP || op == MIR_BRANCH || op == MIR_RETURN;
}
static MirValidateStatus validate_metadata(const MirModule *module, const MirFunction *function){
    if (!function->name || !function->name[0] || function->id < 0)
        return MIR_VALID_INVALID_FUNCTION;
    if (!kind_valid(function->return_kind))
        return MIR_VALID_INVALID_FUNCTION;
    if (function->lexical_parent_id < -1)
        return MIR_VALID_INVALID_FUNCTION;
    if (function->lexical_parent_id >= 0){
        if (function->lexical_parent_id == function->id || !find_by_id(module, function->lexical_parent_id))
            return MIR_VALID_INVALID_FUNCTION;
    }
    for (size_t i = 0; i < module->function_count; i++){
        if (&module->functions[i] != function && module->functions[i].id == function->id)
            return MIR_VALID_INVALID_FUNCTION;
    }
    if (function->parameter_count && (!function->parameters))
        return MIR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->parameter_count; i++){
        const MirParameter *param = &function->parameters[i];
        if (!param->name || !param->name[0] || param->vreg < 0 || param->variable_id < 0 || !kind_valid(param->kind))
            return MIR_VALID_INVALID_FUNCTION;
        if (!find_slot(function, param->variable_id))
            return MIR_VALID_INVALID_FUNCTION;
        for (size_t j = 0; j < i; j++){
            if (function->parameters[j].vreg == param->vreg || function->parameters[j].variable_id == param->variable_id)
                return MIR_VALID_INVALID_FUNCTION;
        }
    }
    if (function->slot_count && !function->slots)
        return MIR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->slot_count; i++){
        const MirLocalSlot *slot = &function->slots[i];
        if (slot->slot_id < 0 || slot->variable_id < 0 || !slot->name || !slot->name[0] || !kind_valid(slot->kind))
            return MIR_VALID_INVALID_FUNCTION;
        for (size_t j = 0; j < i; j++){
            if (function->slots[j].slot_id == slot->slot_id || function->slots[j].variable_id == slot->variable_id)
                return MIR_VALID_INVALID_FUNCTION;
        }
    }
    if (function->capture_count && !function->captures)
        return MIR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->capture_count; i++){
        const MirCapture *capture = &function->captures[i];
        if (capture->slot_id < 0 || capture->function_id < 0 || capture->variable_id < 0)
            return MIR_VALID_INVALID_FUNCTION;
        if (!find_slot(function, capture->slot_id))
            return MIR_VALID_INVALID_FUNCTION;
        const MirFunction *source = find_by_id(module, capture->function_id);
        if (!source || source->id == function->id)
            return MIR_VALID_INVALID_FUNCTION;
        int found_variable = 0;
        if (source->slots){
            for (size_t s = 0; s < source->slot_count; s++){
                if (source->slots[s].variable_id == capture->variable_id)
                    found_variable = 1;
            }
        }
        if (!found_variable)
            return MIR_VALID_INVALID_FUNCTION;
        for (size_t j = 0; j < i; j++){
            if (function->captures[j].slot_id == capture->slot_id)
                return MIR_VALID_INVALID_FUNCTION;
        }
    }
    return MIR_VALID_OK;
}
static int binary_op_valid_for_cmp(BinaryOp op){
    return op == BINARY_EQ || op == BINARY_NE || op == BINARY_LT || op == BINARY_LE || op == BINARY_GT || op == BINARY_GE;
}
static MirValidateStatus validate_instruction_operands(const MirModule *module, const MirFunction *function, const MirInstruction *instruction){
    (void)function;
    switch (instruction->op){
    case MIR_CONST_INT:
        return instruction->destination >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_CONST_FLOAT:
        return instruction->destination >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_MOV:
    case MIR_NEG:
    case MIR_NOT:
    case MIR_FTOI:
    case MIR_ITOF:
    case MIR_BTOI:
    case MIR_ITOB:
    case MIR_TRUNC32:
    case MIR_TRUNC:
        return instruction->destination >= 0 && instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_ADDR:
        return instruction->destination >= 0 && instruction->slot_id >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_LOAD_MEM:
        return instruction->destination >= 0 && instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_STORE_MEM:
        return instruction->source1 >= 0 && instruction->source2 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_LOAD:
        return instruction->destination >= 0 && instruction->slot_id >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_STORE:
        return instruction->slot_id >= 0 && instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_MOD:
    case MIR_POW:
    case MIR_AND:
    case MIR_OR:
        return instruction->destination >= 0 && instruction->source1 >= 0 && instruction->source2 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_CMP:
        if (instruction->destination < 0 || instruction->source1 < 0 || instruction->source2 < 0 || !binary_op_valid_for_cmp(instruction->binary_op))
            return MIR_VALID_INVALID_INSTRUCTION;
        return MIR_VALID_OK;
    case MIR_FUNC_ADDR:
        return instruction->destination >= 0 && instruction->function_id >= -2 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_STR_ADDR:
        return instruction->destination >= 0 && instruction->int_value >= 0 && (size_t)instruction->int_value < module->string_count ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_PHI: {
        if (instruction->destination < 0 || !instruction->argument_count || !instruction->arguments)
            return MIR_VALID_INVALID_INSTRUCTION;
        for (size_t a = 0; a < instruction->argument_count; a++){
            if (instruction->arguments[a] < 0)
                return MIR_VALID_INVALID_INSTRUCTION;
        }
        return MIR_VALID_OK;
    }
    case MIR_INDIRECT_CALL: {
        if (!instruction->name || !instruction->name[0] || instruction->destination < 0 || instruction->source1 < 0)
            return MIR_VALID_INVALID_CALL;
        if (instruction->function_id != -3 && instruction->function_id != -4)
            return MIR_VALID_INVALID_CALL;
        if (instruction->argument_count && !instruction->arguments)
            return MIR_VALID_INVALID_CALL;
        for (size_t a = 0; a < instruction->argument_count; a++){
            if (instruction->arguments[a] < 0)
                return MIR_VALID_INVALID_INSTRUCTION;
        }
        return MIR_VALID_OK;
    }
    case MIR_CALL: {
        if (!instruction->name || !instruction->name[0] || instruction->destination < 0)
            return MIR_VALID_INVALID_CALL;
        if (instruction->argument_count && !instruction->arguments)
            return MIR_VALID_INVALID_CALL;
        for (size_t a = 0; a < instruction->argument_count; a++){
            if (instruction->arguments[a] < 0)
                return MIR_VALID_INVALID_INSTRUCTION;
        }
        if (instruction->function_id < -2)
            return MIR_VALID_INVALID_CALL;
        if (instruction->function_id == -2){
            if (!instruction->name || !instruction->name[0])
                return MIR_VALID_INVALID_CALL;
            return MIR_VALID_OK;
        }
        if (instruction->function_id >= 0){
            const MirFunction *target = find_by_id(module, instruction->function_id);
            if (!target)
                return MIR_VALID_INVALID_CALL;
            if (instruction->argument_count != target->parameter_count)
                return MIR_VALID_INVALID_CALL;
        } else {
            if (!eval_is_builtin_function(instruction->name))
                return MIR_VALID_INVALID_CALL;
            size_t expected = strcmp(instruction->name, "pow") == 0 ? 2 :
                              strcmp(instruction->name, "input") == 0 ? 0 : 1;
            if (instruction->argument_count != expected)
                return MIR_VALID_INVALID_CALL;
        }
        return MIR_VALID_OK;
    }
    case MIR_JUMP:
        return instruction->label_id >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_BRANCH:
        return instruction->source1 >= 0 && instruction->label_id >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_RETURN:
        return instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    }
    return MIR_VALID_INVALID_INSTRUCTION;
}
static int id_list_contains(const int *ids, size_t count, int id){
    for (size_t i = 0; i < count; i++){
        if (ids[i] == id)
            return 1;
    }
    return 0;
}
static MirValidateStatus validate_blocks(const MirFunction *function){
    if (!function->block_count)
        return MIR_VALID_INVALID_BLOCK;
    if (!function->blocks)
        return MIR_VALID_INVALID_BLOCK;
    for (size_t b = 0; b < function->block_count; b++){
        const MirBasicBlock *block = &function->blocks[b];
        if (block->id != (int)b)
            return MIR_VALID_INVALID_BLOCK;
        if (!block->instruction_count || !block->instructions)
            return MIR_VALID_INVALID_BLOCK;
        if (block->end_index != block->start_index + block->instruction_count)
            return MIR_VALID_INVALID_BLOCK;
        if (b && block->start_index != function->blocks[b - 1].end_index)
            return MIR_VALID_INVALID_BLOCK;
        if (!b && block->start_index != 0)
            return MIR_VALID_INVALID_BLOCK;
        int seen_non_phi = 0;
        for (size_t i = 0; i < block->instruction_count; i++){
            MirOp op = block->instructions[i].op;
            int last = i + 1 == block->instruction_count;
            if (op == MIR_PHI){
                if (seen_non_phi || !block->predecessor_count ||
                    block->instructions[i].argument_count != block->predecessor_count)
                    return MIR_VALID_INVALID_BLOCK;
            } else {
                seen_non_phi = 1;
            }
            if (is_terminator(op) && !last)
                return MIR_VALID_INVALID_BLOCK;
            if (last && !is_terminator(op))
                return MIR_VALID_INVALID_BLOCK;
        }
    }
    for (size_t b = 0; b < function->block_count; b++){
        const MirBasicBlock *block = &function->blocks[b];
        const MirInstruction *terminator = &block->instructions[block->instruction_count - 1];
        int expected[2];
        size_t expected_count = 0;
        if (terminator->op == MIR_RETURN){
            expected_count = 0;
        } else if (terminator->op == MIR_JUMP){
            if (terminator->label_id < 0 || (size_t)terminator->label_id >= function->block_count)
                return MIR_VALID_UNDEFINED_LABEL;
            expected[expected_count++] = terminator->label_id;
        } else {
            if (terminator->label_id < 0 || (size_t)terminator->label_id >= function->block_count)
                return MIR_VALID_UNDEFINED_LABEL;
            expected[expected_count++] = terminator->label_id;
            if (b + 1 >= function->block_count)
                return MIR_VALID_INVALID_BLOCK;
            if ((int)b + 1 != terminator->label_id)
                expected[expected_count++] = (int)b + 1;
        }
        if (block->successor_count != expected_count)
            return MIR_VALID_INVALID_BLOCK;
        for (size_t i = 0; i < expected_count; i++){
            if (!id_list_contains(block->successor_ids, block->successor_count, expected[i]))
                return MIR_VALID_INVALID_BLOCK;
        }
        size_t expected_preds = 0;
        for (size_t p = 0; p < function->block_count; p++){
            const MirBasicBlock *pred = &function->blocks[p];
            for (size_t s = 0; s < pred->successor_count; s++){
                if (pred->successor_ids[s] == (int)b)
                    expected_preds++;
            }
        }
        if (block->predecessor_count != expected_preds)
            return MIR_VALID_INVALID_BLOCK;
        for (size_t i = 0; i < block->predecessor_count; i++){
            int pred = block->predecessor_ids[i];
            if (pred < 0 || (size_t)pred >= function->block_count)
                return MIR_VALID_INVALID_BLOCK;
            if (!id_list_contains(function->blocks[pred].successor_ids, function->blocks[pred].successor_count, (int)b))
                return MIR_VALID_INVALID_BLOCK;
        }
    }
    {
        size_t count = function->block_count;
        unsigned char *reachable = calloc(count, sizeof(*reachable));
        size_t *stack = malloc(count * sizeof(*stack));
        if (!reachable || !stack){
            free(reachable);
            free(stack);
            return MIR_VALID_OUT_OF_MEMORY;
        }
        size_t depth = 0;
        int has_return = 0;
        stack[depth++] = 0;
        reachable[0] = 1;
        while (depth){
            size_t current = stack[--depth];
            const MirBasicBlock *block = &function->blocks[current];
            if (block->instructions[block->instruction_count - 1].op == MIR_RETURN)
                has_return = 1;
            for (size_t s = 0; s < block->successor_count; s++){
                size_t target = (size_t)block->successor_ids[s];
                if (!reachable[target]){
                    reachable[target] = 1;
                    stack[depth++] = target;
                }
            }
        }
        free(stack);
        free(reachable);
        if (!has_return)
            return MIR_VALID_INVALID_RETURN;
    }
    return MIR_VALID_OK;
}

static int compare_mir_ints(const void *a, const void *b){
    int left = *(const int *)a;
    int right = *(const int *)b;
    return (left > right) - (left < right);
}
static const MirLocalSlot *find_slot_by_id(const MirFunction *function, int slot_id){
    for (size_t i = 0; i < function->slot_count; i++){
        if (function->slots[i].slot_id == slot_id)
            return &function->slots[i];
    }
    return NULL;
}
static MirValidateStatus push_mir_id(int **ids, size_t *count, size_t *capacity, int id){
    if (*count == *capacity){
        size_t next_capacity = *capacity ? *capacity * 2 : 16;
        if (next_capacity < *capacity || next_capacity > SIZE_MAX / sizeof(**ids))
            return MIR_VALID_OUT_OF_MEMORY;
        int *next = realloc(*ids, next_capacity * sizeof(**ids));
        if (!next)
            return MIR_VALID_OUT_OF_MEMORY;
        *ids = next;
        *capacity = next_capacity;
    }
    (*ids)[(*count)++] = id;
    return MIR_VALID_OK;
}
static int mir_temp_column(const int *ids, size_t count, int id){
    if (!count)
        return -1;
    const int *found = bsearch(&id, ids, count, sizeof(*ids), compare_mir_ints);
    return found ? (int)(found - ids) : -1;
}
static int mir_instruction_definition(const MirInstruction *instruction){
    switch (instruction->op){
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
    case MIR_MOD:
    case MIR_POW:
    case MIR_CMP:
    case MIR_AND:
    case MIR_OR:
    case MIR_FTOI:
    case MIR_ITOF:
    case MIR_BTOI:
    case MIR_ITOB:
    case MIR_TRUNC32:
    case MIR_TRUNC:
    case MIR_ADDR:
    case MIR_LOAD_MEM:
    case MIR_CALL:
    case MIR_FUNC_ADDR:
    case MIR_STR_ADDR:
    case MIR_PHI:
    case MIR_INDIRECT_CALL:
        return instruction->destination;
    default:
        return -1;
    }
}

static int expected_dest_kind(const MirModule *module, const MirFunction *function, const MirInstruction *instruction, const int *kinds, const int *ids, size_t id_count){
    int src_kind = -1;
    int src2_kind = -1;
    if (instruction->source1 >= 0){
        int col = mir_temp_column(ids, id_count, instruction->source1);
        if (col >= 0)
            src_kind = kinds[col];
    }
    if (instruction->source2 >= 0){
        int col = mir_temp_column(ids, id_count, instruction->source2);
        if (col >= 0)
            src2_kind = kinds[col];
    }
    switch (instruction->op){
    case MIR_CONST_INT: return instruction->kind == MIR_VALUE_BOOL ? MIR_VALUE_BOOL : MIR_VALUE_INT;
    case MIR_CONST_FLOAT: return MIR_VALUE_FLOAT;
    case MIR_MOV: return src_kind;
    case MIR_LOAD: {
        const MirLocalSlot *slot = find_slot_by_id(function, instruction->slot_id);
        return slot ? (int)slot->kind : -2;
    }
    case MIR_NEG:
    case MIR_NOT:
        return src_kind;
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_AND:
    case MIR_OR:
        if (src_kind < 0 || src2_kind < 0)
            return -1;
        return src_kind == src2_kind ? src_kind : -2;
    case MIR_MOD:
        if (src_kind < 0 || src2_kind < 0)
            return -1;
        return src_kind == MIR_VALUE_INT && src2_kind == MIR_VALUE_INT ? MIR_VALUE_INT : -2;
    case MIR_POW:
        return src_kind == MIR_VALUE_FLOAT && src2_kind == MIR_VALUE_FLOAT ? MIR_VALUE_FLOAT : (src_kind < 0 || src2_kind < 0 ? -1 : -2);
    case MIR_CMP:
        return instruction->kind == MIR_VALUE_BOOL ? MIR_VALUE_BOOL : MIR_VALUE_INT;
    case MIR_FTOI:
        return src_kind == MIR_VALUE_FLOAT ? MIR_VALUE_INT : (src_kind < 0 ? -1 : -2);
    case MIR_ITOF:
        return src_kind == MIR_VALUE_INT || src_kind == MIR_VALUE_BOOL ? MIR_VALUE_FLOAT : (src_kind < 0 ? -1 : -2);
    case MIR_BTOI:
        return src_kind == MIR_VALUE_BOOL ? MIR_VALUE_INT : (src_kind < 0 ? -1 : -2);
    case MIR_ITOB:
        return src_kind == MIR_VALUE_INT || src_kind == MIR_VALUE_FLOAT ? MIR_VALUE_BOOL : (src_kind < 0 ? -1 : -2);
    case MIR_TRUNC32:
    case MIR_TRUNC:
        return src_kind == MIR_VALUE_INT ? MIR_VALUE_INT : (src_kind < 0 ? -1 : -2);
    case MIR_ADDR:
        return MIR_VALUE_INT;
    case MIR_LOAD_MEM:
        return instruction->kind;
    case MIR_PHI:
        return (int)instruction->kind;
    case MIR_FUNC_ADDR:
    case MIR_STR_ADDR:
        return MIR_VALUE_INT;
    case MIR_INDIRECT_CALL:
        return (int)instruction->kind;
    case MIR_CALL: {
        if (instruction->function_id == -1 && instruction->name && strcmp(instruction->name, "alloc") == 0){
            return MIR_VALUE_INT;
        }
        if (instruction->function_id == -2){
            return (int)instruction->kind;
        }
        if (instruction->function_id >= 0){
            for (size_t i = 0; i < module->function_count; i++){
                if (module->functions[i].id == instruction->function_id)
                    return module->functions[i].return_kind;
            }
            return -2;
        }
        return MIR_VALUE_FLOAT;
    }
    default:
        return -2;
    }
}
static MirValidateStatus validate_registers(const MirModule *module, const MirFunction *function){
    int *ids = NULL;
    size_t id_count = 0;
    size_t id_capacity = 0;
    MirValidateStatus status = MIR_VALID_OK;
    for (size_t i = 0; i < function->parameter_count && status == MIR_VALID_OK; i++)
        status = push_mir_id(&ids, &id_count, &id_capacity, function->parameters[i].vreg);
    for (size_t b = 0; b < function->block_count && status == MIR_VALID_OK; b++){
        const MirBasicBlock *block = &function->blocks[b];
        for (size_t i = 0; i < block->instruction_count && status == MIR_VALID_OK; i++){
            const MirInstruction *instruction = &block->instructions[i];
            int definition = mir_instruction_definition(instruction);
            if (definition >= 0)
                status = push_mir_id(&ids, &id_count, &id_capacity, definition);
            switch (instruction->op){
            case MIR_MOV:
            case MIR_STORE:
            case MIR_NEG:
            case MIR_NOT:
            case MIR_FTOI:
            case MIR_ITOF:
            case MIR_BTOI:
            case MIR_ITOB:
            case MIR_TRUNC32:
            case MIR_TRUNC:
            case MIR_LOAD_MEM:
            case MIR_BRANCH:
            case MIR_RETURN:
                status = push_mir_id(&ids, &id_count, &id_capacity, instruction->source1);
                break;
            case MIR_LOAD:
                break;
            case MIR_ADD:
            case MIR_SUB:
            case MIR_MUL:
            case MIR_DIV:
            case MIR_MOD:
            case MIR_POW:
            case MIR_CMP:
            case MIR_AND:
            case MIR_OR:
                status = push_mir_id(&ids, &id_count, &id_capacity, instruction->source1);
                if (status == MIR_VALID_OK)
                    status = push_mir_id(&ids, &id_count, &id_capacity, instruction->source2);
                break;
            case MIR_PHI:
                for (size_t a = 0; a < instruction->argument_count && status == MIR_VALID_OK; a++)
                    status = push_mir_id(&ids, &id_count, &id_capacity, instruction->arguments[a]);
                break;
            case MIR_CALL:
                for (size_t a = 0; a < instruction->argument_count && status == MIR_VALID_OK; a++)
                    status = push_mir_id(&ids, &id_count, &id_capacity, instruction->arguments[a]);
                break;
            case MIR_INDIRECT_CALL:
                if (status == MIR_VALID_OK)
                    status = push_mir_id(&ids, &id_count, &id_capacity, instruction->source1);
                for (size_t a = 0; a < instruction->argument_count && status == MIR_VALID_OK; a++)
                    status = push_mir_id(&ids, &id_count, &id_capacity, instruction->arguments[a]);
                break;
            default:
                break;
            }
        }
    }
    if (status != MIR_VALID_OK){
        free(ids);
        return status;
    }
    if (id_count > 1)
        qsort(ids, id_count, sizeof(*ids), compare_mir_ints);
    size_t unique = 0;
    for (size_t i = 0; i < id_count; i++){
        if (i == 0 || ids[i] != ids[i - 1])
            ids[unique++] = ids[i];
    }
    id_count = unique;
    int *kinds = NULL;
    if (id_count){
        kinds = malloc(id_count * sizeof(*kinds));
        if (!kinds){
            free(ids);
            return MIR_VALID_OUT_OF_MEMORY;
        }
        for (size_t i = 0; i < id_count; i++)
            kinds[i] = -1;
    }
    for (size_t i = 0; i < function->parameter_count; i++){
        int column = mir_temp_column(ids, id_count, function->parameters[i].vreg);
        if (column >= 0)
            kinds[column] = function->parameters[i].kind;
    }
    for (size_t b = 0; b < function->block_count && status == MIR_VALID_OK; b++){
        const MirBasicBlock *block = &function->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++){
            const MirInstruction *instruction = &block->instructions[i];
            if ((instruction->op == MIR_LOAD || instruction->op == MIR_STORE) && !find_slot_by_id(function, instruction->slot_id)){
                status = MIR_VALID_UNDEFINED_SLOT;
                break;
            }
        }
    }
    int changed = 1;
    while (status == MIR_VALID_OK && changed){
        changed = 0;
        for (size_t b = 0; b < function->block_count && status == MIR_VALID_OK; b++){
            const MirBasicBlock *block = &function->blocks[b];
            for (size_t i = 0; i < block->instruction_count && status == MIR_VALID_OK; i++){
                const MirInstruction *instruction = &block->instructions[i];
                if (instruction->op == MIR_CALL && instruction->function_id >= 0){
                    const MirFunction *target = find_by_id(module, instruction->function_id);
                    if (!target){
                        status = MIR_VALID_INVALID_CALL;
                        break;
                    }
                    for (size_t a = 0; a < instruction->argument_count; a++){
                        int column = mir_temp_column(ids, id_count, instruction->arguments[a]);
                        if (column >= 0 && kinds[column] >= 0 && kinds[column] != (int)target->parameters[a].kind)
                            status = MIR_VALID_INVALID_KIND;
                    }
                    if (status != MIR_VALID_OK)
                        break;
                }
                int definition = mir_instruction_definition(instruction);
                if (definition < 0)
                    continue;
                int expected = expected_dest_kind(module, function, instruction, kinds, ids, id_count);
                if (expected == -2){
                    status = MIR_VALID_INVALID_KIND;
                    break;
                }
                if (expected < 0)
                    continue;
                int column = mir_temp_column(ids, id_count, definition);
                if (column < 0)
                    continue;
                if (kinds[column] < 0){
                    kinds[column] = expected;
                    changed = 1;
                } else if (kinds[column] != expected){
                    status = MIR_VALID_INVALID_KIND;
                    break;
                }
            }
        }
    }
    if (status == MIR_VALID_OK && id_count){
        size_t block_count = function->block_count;
        size_t words = (id_count + 63) / 64;
        unsigned char *reachable = NULL;
        unsigned long long *in_bits = NULL;
        unsigned long long *scratch = NULL;
        size_t *stack = NULL;
        if (block_count <= SIZE_MAX / (words * sizeof(*in_bits))){
            reachable = calloc(block_count, sizeof(*reachable));
            stack = malloc(block_count * sizeof(*stack));
            in_bits = malloc(block_count * words * sizeof(*in_bits));
            scratch = malloc(words * sizeof(*scratch));
        }
        if (!reachable || !stack || !in_bits || !scratch){
            free(reachable);
            free(stack);
            free(in_bits);
            free(scratch);
            free(kinds);
            free(ids);
            return MIR_VALID_OUT_OF_MEMORY;
        }
        size_t depth = 0;
        stack[depth++] = 0;
        reachable[0] = 1;
        while (depth){
            size_t current = stack[--depth];
            const MirBasicBlock *block = &function->blocks[current];
            for (size_t s = 0; s < block->successor_count; s++){
                size_t target = (size_t)block->successor_ids[s];
                if (!reachable[target]){
                    reachable[target] = 1;
                    stack[depth++] = target;
                }
            }
        }
        memset(in_bits, 0xFF, block_count * words * sizeof(*in_bits));
        memset(in_bits, 0, words * sizeof(*in_bits));
        for (size_t i = 0; i < function->parameter_count; i++){
            int column = mir_temp_column(ids, id_count, function->parameters[i].vreg);
            if (column >= 0)
                in_bits[column / 64] |= 1ULL << (column % 64);
        }
        int analysis_changed = 1;
        while (analysis_changed){
            analysis_changed = 0;
            for (size_t b = 1; b < block_count; b++){
                if (!reachable[b])
                    continue;
                memset(scratch, 0xFF, words * sizeof(*scratch));
                int first = 1;
                const MirBasicBlock *block = &function->blocks[b];
                for (size_t p = 0; p < block->predecessor_count; p++){
                    int pred = block->predecessor_ids[p];
                    if (pred < 0 || !reachable[pred])
                        continue;
                    for (size_t w = 0; w < words; w++){
                        unsigned long long pred_out = in_bits[(size_t)pred * words + w];
                        const MirBasicBlock *pred_block = &function->blocks[pred];
                        for (size_t i = 0; i < pred_block->instruction_count; i++){
                            int definition = mir_instruction_definition(&pred_block->instructions[i]);
                            if (definition >= 0){
                                int column = mir_temp_column(ids, id_count, definition);
                                if (column >= 0 && (size_t)column / 64 == w)
                                    pred_out |= 1ULL << (column % 64);
                            }
                        }
                        if (first)
                            scratch[w] = pred_out;
                        else
                            scratch[w] &= pred_out;
                    }
                    first = 0;
                }
                if (first)
                    memset(scratch, 0, words * sizeof(*scratch));
                if (memcmp(scratch, &in_bits[b * words], words * sizeof(*scratch)) != 0){
                    memcpy(&in_bits[b * words], scratch, words * sizeof(*scratch));
                    analysis_changed = 1;
                }
            }
        }
        for (size_t b = 0; b < block_count && status == MIR_VALID_OK; b++){
            if (!reachable[b])
                continue;
            memcpy(scratch, &in_bits[b * words], words * sizeof(*scratch));
            const MirBasicBlock *block = &function->blocks[b];
            for (size_t i = 0; i < block->instruction_count && status == MIR_VALID_OK; i++){
                const MirInstruction *instruction = &block->instructions[i];
                /* Check uses through a small local switch reusing column lookups. */
                int undefined = 0;
                switch (instruction->op){
                case MIR_MOV:
                case MIR_STORE:
                case MIR_NEG:
                case MIR_NOT:
                case MIR_FTOI:
                case MIR_ITOF:
                case MIR_BTOI:
                case MIR_ITOB:
                case MIR_TRUNC32:
                case MIR_TRUNC:
                case MIR_LOAD_MEM:
                case MIR_BRANCH:
                case MIR_RETURN: {
                    int column = mir_temp_column(ids, id_count, instruction->source1);
                    undefined = column < 0 || !(scratch[column / 64] >> (column % 64) & 1ULL);
                    break;
                }
                case MIR_ADD:
                case MIR_SUB:
                case MIR_MUL:
                case MIR_DIV:
                case MIR_MOD:
                case MIR_POW:
                case MIR_CMP:
                case MIR_AND:
                case MIR_OR: {
                    int c1 = mir_temp_column(ids, id_count, instruction->source1);
                    int c2 = mir_temp_column(ids, id_count, instruction->source2);
                    undefined = c1 < 0 || c2 < 0 || !(scratch[c1 / 64] >> (c1 % 64) & 1ULL) || !(scratch[c2 / 64] >> (c2 % 64) & 1ULL);
                    break;
                }
                case MIR_CALL:
                    for (size_t a = 0; a < instruction->argument_count; a++){
                        int column = mir_temp_column(ids, id_count, instruction->arguments[a]);
                        if (column < 0 || !(scratch[column / 64] >> (column % 64) & 1ULL))
                            undefined = 1;
                    }
                    break;
                case MIR_INDIRECT_CALL: {
                    int column = mir_temp_column(ids, id_count, instruction->source1);
                    if (column < 0 || !(scratch[column / 64] >> (column % 64) & 1ULL))
                        undefined = 1;
                    for (size_t a = 0; a < instruction->argument_count; a++){
                        column = mir_temp_column(ids, id_count, instruction->arguments[a]);
                        if (column < 0 || !(scratch[column / 64] >> (column % 64) & 1ULL))
                            undefined = 1;
                    }
                    break;
                }
                default:
                    break;
                }
                if (undefined){
                    status = MIR_VALID_UNDEFINED_REGISTER;
                    break;
                }
                int definition = mir_instruction_definition(instruction);
                if (definition >= 0){
                    int column = mir_temp_column(ids, id_count, definition);
                    if (column >= 0)
                        scratch[column / 64] |= 1ULL << (column % 64);
                }
            }
        }
        free(scratch);
        free(in_bits);
        free(stack);
        free(reachable);
        if (status != MIR_VALID_OK){
            free(kinds);
            free(ids);
            return status;
        }
    }
    free(kinds);
    free(ids);
    return status;
}
MirValidateStatus mir_validate(const MirModule *module){
    if (!module)
        return MIR_VALID_INVALID_MODULE;
    if (module->function_count && !module->functions)
        return MIR_VALID_INVALID_MODULE;
    for (size_t f = 0; f < module->function_count; f++){
        const MirFunction *function = &module->functions[f];
        MirValidateStatus status = validate_metadata(module, function);
        if (status != MIR_VALID_OK)
            return status;
        status = validate_blocks(function);
        if (status != MIR_VALID_OK)
            return status;
        for (size_t b = 0; b < function->block_count; b++){
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++){
                status = validate_instruction_operands(module, function, &function->blocks[b].instructions[i]);
                if (status != MIR_VALID_OK)
                    return status;
            }
        }
        status = validate_registers(module, function);
        if (status != MIR_VALID_OK)
            return status;
    }
    return MIR_VALID_OK;
}
const char *mir_validate_status_string(MirValidateStatus status){
    switch (status){
    case MIR_VALID_OK: return "ok";
    case MIR_VALID_INVALID_MODULE: return "invalid module";
    case MIR_VALID_INVALID_FUNCTION: return "invalid function";
    case MIR_VALID_INVALID_BLOCK: return "invalid block";
    case MIR_VALID_INVALID_INSTRUCTION: return "invalid instruction";
    case MIR_VALID_UNDEFINED_REGISTER: return "undefined register";
    case MIR_VALID_UNDEFINED_SLOT: return "undefined slot";
    case MIR_VALID_UNDEFINED_LABEL: return "undefined label";
    case MIR_VALID_INVALID_CALL: return "invalid call";
    case MIR_VALID_INVALID_KIND: return "invalid kind";
    case MIR_VALID_INVALID_RETURN: return "invalid return";
    case MIR_VALID_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
