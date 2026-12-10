/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mir_validate.h"
#include "eval.h"
static int kind_valid(MirValueKind kind){
    return kind == MIR_VALUE_INT || kind == MIR_VALUE_FLOAT;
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
        return instruction->destination >= 0 && instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_LOAD:
        return instruction->destination >= 0 && instruction->slot_id >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_STORE:
        return instruction->slot_id >= 0 && instruction->source1 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_POW:
    case MIR_AND:
    case MIR_OR:
        return instruction->destination >= 0 && instruction->source1 >= 0 && instruction->source2 >= 0 ? MIR_VALID_OK : MIR_VALID_INVALID_INSTRUCTION;
    case MIR_CMP:
        if (instruction->destination < 0 || instruction->source1 < 0 || instruction->source2 < 0 || !binary_op_valid_for_cmp(instruction->binary_op))
            return MIR_VALID_INVALID_INSTRUCTION;
        return MIR_VALID_OK;
    case MIR_CALL: {
        if (!instruction->name || !instruction->name[0] || instruction->destination < 0)
            return MIR_VALID_INVALID_CALL;
        if (instruction->argument_count && !instruction->arguments)
            return MIR_VALID_INVALID_CALL;
        for (size_t a = 0; a < instruction->argument_count; a++){
            if (instruction->arguments[a] < 0)
                return MIR_VALID_INVALID_INSTRUCTION;
        }
        if (instruction->function_id < -1)
            return MIR_VALID_INVALID_CALL;
        if (instruction->function_id >= 0){
            const MirFunction *target = find_by_id(module, instruction->function_id);
            if (!target)
                return MIR_VALID_INVALID_CALL;
            if (instruction->argument_count != target->parameter_count)
                return MIR_VALID_INVALID_CALL;
        } else {
            if (!eval_is_builtin_function(instruction->name))
                return MIR_VALID_INVALID_CALL;
            size_t expected = strcmp(instruction->name, "pow") == 0 ? 2 : 1;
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
        for (size_t i = 0; i < block->instruction_count; i++){
            MirOp op = block->instructions[i].op;
            int last = i + 1 == block->instruction_count;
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
    return MIR_VALID_OK;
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
