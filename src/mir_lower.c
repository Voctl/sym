/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "ir_cfg.h"
#include "ir_validate.h"
#include "mir_lower.h"
#include "mir_validate.h"
static char *copy_string(const char *text){
    if (!text)
        text = "";
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (!copy)
        return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}
static int compare_ints(const void *a, const void *b){
    int left = *(const int *)a;
    int right = *(const int *)b;
    return (left > right) - (left < right);
}
typedef struct {
    int *temps;
    size_t temp_count;
    int *vregs;
    int next_vreg;
    MirLowerStatus status;
} TempMap;
static int temp_column(const TempMap *map, int temp){
    for (size_t i = 0; i < map->temp_count; i++){
        if (map->temps[i] == temp)
            return (int)i;
    }
    return -1;
}
static int allocate_vreg(TempMap *map){
    if (map->next_vreg == INT_MAX){
        map->status = MIR_LOWER_OUT_OF_MEMORY;
        return -1;
    }
    return map->next_vreg++;
}
static int use_temp(TempMap *map, int temp){
    int column = temp_column(map, temp);
    if (column < 0){
        map->status = MIR_LOWER_INVALID_IR;
        return -1;
    }
    if (map->vregs[column] < 0)
        map->vregs[column] = allocate_vreg(map);
    return map->vregs[column];
}
static int def_temp(TempMap *map, int temp){
    int column = temp_column(map, temp);
    if (column < 0){
        map->status = MIR_LOWER_INVALID_IR;
        return -1;
    }
    /* One IR temp keeps one vreg for its whole lifetime. The result
     * slot is rewritten constantly, and short-circuit lowering defines
     * a temp on several mutually exclusive paths; both need every
     * definition to land in the same register. Comparison results are
     * the exception and allocate a fresh int register at their
     * definition site (see the BINARY case in convert_function). */
    if (map->vregs[column] < 0)
        map->vregs[column] = allocate_vreg(map);
    return map->vregs[column];
}
static MirLowerStatus append_instruction(MirBasicBlock *block, const MirInstruction *instruction){
    if (block->instruction_count == SIZE_MAX / sizeof(*block->instructions))
        return MIR_LOWER_OUT_OF_MEMORY;
    MirInstruction *next = realloc(block->instructions, (block->instruction_count + 1) * sizeof(*next));
    if (!next)
        return MIR_LOWER_OUT_OF_MEMORY;
    block->instructions = next;
    block->instructions[block->instruction_count++] = *instruction;
    return MIR_LOWER_OK;
}
static MirInstruction base_instruction(const IrInstruction *instruction){
    MirInstruction out;
    memset(&out, 0, sizeof(out));
    out.op = MIR_MOV;
    out.line = instruction ? instruction->line : 0;
    out.column = instruction ? instruction->column : 0;
    out.destination = -1;
    out.source1 = -1;
    out.source2 = -1;
    out.slot_id = -1;
    out.label_id = -1;
    out.function_id = -1;
    out.kind = MIR_VALUE_FLOAT;
    return out;
}
static int append_temp_id(int **ids, size_t *count, size_t *capacity, int id){
    if (id < 0)
        return 1;
    if (*count == *capacity){
        size_t next_capacity = *capacity ? *capacity * 2 : 16;
        if (next_capacity < *capacity || next_capacity > SIZE_MAX / sizeof(**ids))
            return 0;
        int *next = realloc(*ids, next_capacity * sizeof(**ids));
        if (!next)
            return 0;
        *ids = next;
        *capacity = next_capacity;
    }
    (*ids)[(*count)++] = id;
    return 1;
}
static int is_definition_op(IrOp op){
    return op == IR_CONST || op == IR_LOAD || op == IR_UNARY || op == IR_BINARY || op == IR_CALL || op == IR_MOV || op == IR_CAST || op == IR_ADDR || op == IR_LOAD_MEM || op == IR_TRUNC32 || op == IR_TRUNC || op == IR_FUNC_ADDR || op == IR_INDIRECT_CALL || op == IR_STR_ADDR;
}
static int variable_kind_of(const IrFunction *function, int variable_id){
    for (size_t i = 0; i < function->capture_count; i++){
        if (function->captures[i].local_id == variable_id)
            return function->captures[i].is_bool ? 2 : function->captures[i].is_int ? 1 : 0;
    }
    for (size_t i = 0; i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if ((instruction->op == IR_LOAD || instruction->op == IR_STORE || instruction->op == IR_DECLARE) &&
            instruction->variable_id == variable_id)
            return instruction->is_bool ? 2 : instruction->is_int ? 1 : 0;
    }
    return 0;
}
static int function_return_kind(const IrFunction *function){
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_RETURN)
            return function->instructions[i].is_bool ? 2 : function->instructions[i].is_int ? 1 : 0;
    }
    return 0;
}
static MirValueKind kind_of(int kind){
    return kind == 2 ? MIR_VALUE_BOOL : kind == 1 ? MIR_VALUE_INT : MIR_VALUE_FLOAT;
}
static int ir_kind_of(const IrInstruction *instruction){
    return instruction->is_bool ? 2 : instruction->is_int ? 1 : 0;
}
static int collect_temps(const IrFunction *function, TempMap *map){
    memset(map, 0, sizeof(*map));
    size_t capacity = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if (is_definition_op(instruction->op) && !append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->destination))
            return 0;
        switch (instruction->op){
        case IR_MOV:
        case IR_STORE:
        case IR_DECLARE:
        case IR_UNARY:
        case IR_BRANCH:
        case IR_RETURN:
        case IR_CAST:
        case IR_TRUNC32:
        case IR_TRUNC:
        case IR_LOAD_MEM:
            if (!append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->source1))
                return 0;
            break;
        case IR_STORE_MEM:
            if (!append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->source1) ||
                !append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->source2))
                return 0;
            break;
        case IR_BINARY:
            if (!append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->source1) ||
                !append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->source2))
                return 0;
            break;
        case IR_CALL:
            for (size_t a = 0; a < instruction->argument_count; a++){
                if (!append_temp_id(&map->temps, &map->temp_count, &capacity, instruction->arguments[a]))
                    return 0;
            }
            break;
        default:
            break;
        }
    }
    if (map->temp_count > 1)
        qsort(map->temps, map->temp_count, sizeof(*map->temps), compare_ints);
    size_t unique = 0;
    for (size_t i = 0; i < map->temp_count; i++){
        if (i == 0 || map->temps[i] != map->temps[i - 1])
            map->temps[unique++] = map->temps[i];
    }
    map->temp_count = unique;
    if (unique){
        map->vregs = malloc(unique * sizeof(*map->vregs));
        if (!map->vregs)
            return 0;
        for (size_t i = 0; i < unique; i++)
            map->vregs[i] = -1;
    }
    return 1;
}
static MirLowerStatus build_slots(const IrFunction *function, MirFunction *out){
    int *variables = NULL;
    size_t count = 0;
    size_t capacity = 0;
    MirLowerStatus status = MIR_LOWER_OK;
    for (size_t i = 0; i < function->parameter_count && status == MIR_LOWER_OK; i++){
        if (!append_temp_id(&variables, &count, &capacity, function->parameter_ids[i]))
            status = MIR_LOWER_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->capture_count && status == MIR_LOWER_OK; i++){
        if (!append_temp_id(&variables, &count, &capacity, function->captures[i].local_id))
            status = MIR_LOWER_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->instruction_count && status == MIR_LOWER_OK; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if ((instruction->op == IR_LOAD || instruction->op == IR_STORE || instruction->op == IR_DECLARE ||
             instruction->op == IR_ADDR) &&
            !append_temp_id(&variables, &count, &capacity, instruction->variable_id))
            status = MIR_LOWER_OUT_OF_MEMORY;
    }
    if (status == MIR_LOWER_OK && count){
        for (size_t i = 0; i < count; i++){
            int duplicate = 0;
            for (size_t j = 0; j < i; j++){
                if (variables[j] == variables[i])
                    duplicate = 1;
            }
            if (duplicate)
                continue;
            const char *name = NULL;
            for (size_t p = 0; p < function->parameter_count && !name; p++){
                if (function->parameter_ids[p] == variables[i])
                    name = function->parameters[p];
            }
            for (size_t k = 0; k < function->instruction_count && !name; k++){
                const IrInstruction *instruction = &function->instructions[k];
                if (instruction->variable_id == variables[i] && instruction->name && instruction->name[0])
                    name = instruction->name;
            }
            if (!name)
                name = "local";
            MirLocalSlot *slots = realloc(out->slots, (out->slot_count + 1) * sizeof(*slots));
            if (!slots){
                status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            }
            out->slots = slots;
            MirLocalSlot *slot = &out->slots[out->slot_count];
            memset(slot, 0, sizeof(*slot));
            slot->slot_id = variables[i];
            slot->variable_id = variables[i];
            slot->kind = kind_of(variable_kind_of(function, variables[i]));
            slot->array_length = 0;
            for (size_t k = 0; k < function->instruction_count; k++){
                const IrInstruction *candidate = &function->instructions[k];
                if (candidate->op == IR_DECLARE && candidate->variable_id == variables[i] && candidate->array_length > slot->array_length)
                    slot->array_length = candidate->array_length;
            }
            if (!slot->array_length){
                for (size_t pi = 0; pi < function->parameter_count; pi++){
                    if (function->parameter_ids[pi] == variables[i] && function->parameter_sizes && function->parameter_sizes[pi])
                        slot->array_length = (function->parameter_sizes[pi] + 7) / 8;
                }
            }
            for (size_t pi = 0; pi < function->parameter_count; pi++){
                if (function->parameter_ids && function->parameter_ids[pi] == variables[i] && function->parameter_kinds)
                    slot->kind = kind_of(function->parameter_kinds[pi]);
            }
            slot->name = copy_string(name);
            if (!slot->name){
                status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            }
            out->slot_count++;
        }
    }
    free(variables);
    return status;
}
static int block_for_label(const IrFunction *function, const IrCfgFunction *cfg_function, int label){
    for (size_t i = 0; i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if (instruction->op == IR_LABEL && instruction->label == label){
            for (size_t b = 0; b < cfg_function->block_count; b++){
                if (i >= cfg_function->blocks[b].start_index && i < cfg_function->blocks[b].end_index)
                    return (int)b;
            }
        }
    }
    return -1;
}
static MirLowerStatus emit_named_store(MirBasicBlock *block, const IrInstruction *source, int slot_id, int value_vreg, MirValueKind kind){
    MirInstruction out = base_instruction(source);
    out.op = MIR_STORE;
    out.kind = kind;
    out.source1 = value_vreg;
    out.slot_id = slot_id;
    out.name = copy_string(source ? source->name : NULL);
    if (source && source->name && !out.name)
        return MIR_LOWER_OUT_OF_MEMORY;
    MirLowerStatus status = append_instruction(block, &out);
    if (status != MIR_LOWER_OK)
        free(out.name);
    return status;
}
static MirLowerStatus convert_function(const IrFunction *function, const IrCfgFunction *cfg_function, MirFunction *out){
    memset(out, 0, sizeof(*out));
    out->id = function->id;
    out->lexical_parent_id = function->lexical_parent_id;
    out->return_kind = kind_of(function_return_kind(function));
    out->return_size = function->return_size;
    out->return_is_aggregate = function->return_is_aggregate;
    out->name = copy_string(function->name);
    if (!out->name)
        return MIR_LOWER_OUT_OF_MEMORY;
    MirLowerStatus status = build_slots(function, out);
    if (status != MIR_LOWER_OK)
        return status;
    if (function->parameter_count){
        out->parameters = calloc(function->parameter_count, sizeof(*out->parameters));
        if (!out->parameters)
            return MIR_LOWER_OUT_OF_MEMORY;
        out->parameter_count = function->parameter_count;
        for (size_t i = 0; i < function->parameter_count; i++){
            MirParameter *param = &out->parameters[i];
            param->vreg = (int)i;
            param->variable_id = function->parameter_ids[i];
            param->kind = function->parameter_kinds ? kind_of(function->parameter_kinds[i])
                : kind_of(variable_kind_of(function, function->parameter_ids[i]));
            param->size_bytes = function->parameter_sizes ? function->parameter_sizes[i] : 0;
            param->is_aggregate = param->size_bytes > 0;
            param->name = copy_string(function->parameters[i]);
            if (!param->name)
                return MIR_LOWER_OUT_OF_MEMORY;
        }
    }
    if (function->capture_count){
        out->captures = malloc(function->capture_count * sizeof(*out->captures));
        if (!out->captures)
            return MIR_LOWER_OUT_OF_MEMORY;
        out->capture_count = function->capture_count;
        for (size_t i = 0; i < function->capture_count; i++){
            out->captures[i].slot_id = function->captures[i].local_id;
            out->captures[i].function_id = function->captures[i].function_id;
            out->captures[i].variable_id = function->captures[i].variable_id;
        }
    }
    TempMap map;
    if (!collect_temps(function, &map)){
        free(map.temps);
        free(map.vregs);
        return MIR_LOWER_OUT_OF_MEMORY;
    }
    map.next_vreg = (int)function->parameter_count;
    map.status = MIR_LOWER_OK;
    if (cfg_function->block_count > SIZE_MAX / sizeof(*out->blocks)){
        free(map.temps);
        free(map.vregs);
        return MIR_LOWER_OUT_OF_MEMORY;
    }
    out->blocks = calloc(cfg_function->block_count, sizeof(*out->blocks));
    if (!out->blocks && cfg_function->block_count){
        free(map.temps);
        free(map.vregs);
        return MIR_LOWER_OUT_OF_MEMORY;
    }
    out->block_count = cfg_function->block_count;
    for (size_t b = 0; b < cfg_function->block_count && status == MIR_LOWER_OK; b++){
        MirBasicBlock *block = &out->blocks[b];
        const IrBasicBlock *source_block = &cfg_function->blocks[b];
        block->id = (int)b;
        block->immediate_dominator = source_block->immediate_dominator;
        block->reachable = source_block->reachable;
        block->has_return = source_block->has_return;
        if (b == 0){
            for (size_t p = 0; p < function->parameter_count && status == MIR_LOWER_OK; p++)
                status = emit_named_store(block, function->instruction_count ? &function->instructions[0] : NULL,
                    function->parameter_ids[p], (int)p, out->parameters[p].kind);
        }
        for (size_t i = source_block->start_index; i < source_block->end_index && status == MIR_LOWER_OK; i++){
            const IrInstruction *instruction = &function->instructions[i];
            MirInstruction out_instruction = base_instruction(instruction);
            int destination = -1;
            int source1 = -1;
            int source2 = -1;
            switch (instruction->op){
            case IR_CONST:
                destination = def_temp(&map, instruction->destination);
                out_instruction.destination = destination;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                if (instruction->is_int || instruction->is_bool){
                    out_instruction.op = MIR_CONST_INT;
                    out_instruction.int_value = instruction->int_value;
                } else {
                    out_instruction.op = MIR_CONST_FLOAT;
                    out_instruction.float_value = instruction->constant_value;
                }
                break;
            case IR_MOV:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_MOV;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                break;
            case IR_LOAD:
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_LOAD;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.destination = destination;
                out_instruction.slot_id = instruction->variable_id;
                out_instruction.name = copy_string(instruction->name);
                if (instruction->name && !out_instruction.name)
                    status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            case IR_STORE:
            case IR_DECLARE: {
                source1 = use_temp(&map, instruction->source1);
                MirInstruction store = base_instruction(instruction);
                store.op = MIR_STORE;
                store.kind = kind_of(ir_kind_of(instruction));
                store.source1 = source1;
                store.slot_id = instruction->variable_id;
                store.name = copy_string(instruction->name);
                if (instruction->name && !store.name)
                    status = MIR_LOWER_OUT_OF_MEMORY;
                else {
                    status = append_instruction(block, &store);
                    if (status != MIR_LOWER_OK)
                        free(store.name);
                }
                continue;
            }
            case IR_TRUNC:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_TRUNC;
                out_instruction.kind = MIR_VALUE_INT;
                out_instruction.int_value = instruction->int_value;
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                break;
            case IR_TRUNC32:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_TRUNC32;
                out_instruction.kind = MIR_VALUE_INT;
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                break;
            case IR_ADDR:
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_ADDR;
                out_instruction.kind = MIR_VALUE_INT;
                out_instruction.destination = destination;
                out_instruction.slot_id = instruction->variable_id;
                out_instruction.name = copy_string(instruction->name);
                if (instruction->name && !out_instruction.name)
                    status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            case IR_FUNC_ADDR:
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_FUNC_ADDR;
                out_instruction.kind = MIR_VALUE_INT;
                out_instruction.destination = destination;
                out_instruction.function_id = instruction->function_id;
                out_instruction.int_value = instruction->int_value;
                out_instruction.name = copy_string(instruction->name);
                if (instruction->name && !out_instruction.name)
                    status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            case IR_STR_ADDR:
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_STR_ADDR;
                out_instruction.kind = MIR_VALUE_INT;
                out_instruction.destination = destination;
                out_instruction.int_value = instruction->int_value;
                break;
            case IR_LOAD_MEM:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                out_instruction.op = MIR_LOAD_MEM;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                out_instruction.int_value = instruction->int_value;
                break;
            case IR_STORE_MEM:
                source1 = use_temp(&map, instruction->source1);
                source2 = use_temp(&map, instruction->source2);
                out_instruction.op = MIR_STORE_MEM;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.source1 = source1;
                out_instruction.source2 = source2;
                out_instruction.int_value = instruction->int_value;
                break;
            case IR_CAST:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                {
                    int dest_kind = ir_kind_of(instruction);
                    int src_kind = instruction->source_is_bool ? 2 : instruction->source_is_int ? 1 : 0;
                    if (dest_kind == 1 && src_kind == 0)
                        out_instruction.op = MIR_FTOI;
                    else if (dest_kind == 1 && src_kind == 2)
                        out_instruction.op = MIR_BTOI;
                    else if (dest_kind == 0 && src_kind != 0)
                        out_instruction.op = MIR_ITOF;
                    else if (dest_kind == 2 && src_kind != 2)
                        out_instruction.op = MIR_ITOB;
                    else
                        out_instruction.op = MIR_MOV;
                }
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                break;
            case IR_UNARY:
                source1 = use_temp(&map, instruction->source1);
                destination = def_temp(&map, instruction->destination);
                if (instruction->unary_op == UNARY_NEGATIVE)
                    out_instruction.op = MIR_NEG;
                else if (instruction->unary_op == UNARY_NOT)
                    out_instruction.op = MIR_NOT;
                else if (instruction->unary_op == UNARY_POSITIVE)
                    out_instruction.op = MIR_MOV;
                else {
                    status = MIR_LOWER_INVALID_IR;
                    break;
                }
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                break;
            case IR_BINARY:
                source1 = use_temp(&map, instruction->source1);
                source2 = use_temp(&map, instruction->source2);
                destination = def_temp(&map, instruction->destination);
                out_instruction.destination = destination;
                out_instruction.source1 = source1;
                out_instruction.source2 = source2;
                out_instruction.binary_op = instruction->binary_op;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                switch (instruction->binary_op){
                case BINARY_ADD: out_instruction.op = MIR_ADD; break;
                case BINARY_SUB: out_instruction.op = MIR_SUB; break;
                case BINARY_MUL: out_instruction.op = MIR_MUL; break;
                case BINARY_DIV: out_instruction.op = MIR_DIV; break;
                case BINARY_MOD: out_instruction.op = MIR_MOD; break;
                case BINARY_POW: out_instruction.op = MIR_POW; break;
                case BINARY_AND: out_instruction.op = MIR_AND; break;
                case BINARY_OR: out_instruction.op = MIR_OR; break;
                case BINARY_EQ:
                case BINARY_NE:
                case BINARY_LT:
                case BINARY_LE:
                case BINARY_GT:
                case BINARY_GE: {
                    if (ir_kind_of(instruction) == 2){
                        /* Typed comparison: the CMP result register is
                         * the bool temp itself, no conversion. */
                        out_instruction.op = MIR_CMP;
                        out_instruction.kind = MIR_VALUE_BOOL;
                        break;
                    }
                    /* The integer result gets its own register; the
                     * float conversion below becomes the temp's vreg. */
                    destination = allocate_vreg(&map);
                    out_instruction.destination = destination;
                    out_instruction.op = MIR_CMP;
                    out_instruction.kind = MIR_VALUE_INT;
                    status = append_instruction(block, &out_instruction);
                    if (status == MIR_LOWER_OK){
                        int column = temp_column(&map, instruction->destination);
                        int converted = allocate_vreg(&map);
                        if (column >= 0)
                            map.vregs[column] = converted;
                        MirInstruction convert = base_instruction(instruction);
                        convert.op = MIR_ITOF;
                        convert.destination = converted;
                        convert.source1 = destination;
                        status = append_instruction(block, &convert);
                    }
                    continue;
                }
                default:
                    status = MIR_LOWER_INVALID_IR;
                    break;
                }
                break;
            case IR_INDIRECT_CALL:
            case IR_CALL: {
                int *arguments = NULL;
                if (instruction->argument_count){
                    arguments = malloc(instruction->argument_count * sizeof(*arguments));
                    if (!arguments){
                        status = MIR_LOWER_OUT_OF_MEMORY;
                        break;
                    }
                    for (size_t a = 0; a < instruction->argument_count; a++)
                        arguments[a] = use_temp(&map, instruction->arguments[a]);
                }
                destination = def_temp(&map, instruction->destination);
                if (instruction->argument_sizes){
                    out_instruction.argument_sizes = malloc(instruction->argument_count * sizeof(*out_instruction.argument_sizes));
                    out_instruction.argument_classes = malloc(instruction->argument_count * 2 * sizeof(*out_instruction.argument_classes));
                    if (!out_instruction.argument_sizes || !out_instruction.argument_classes){
                        free(out_instruction.argument_sizes);
                        free(out_instruction.argument_classes);
                        out_instruction.argument_sizes = NULL;
                        out_instruction.argument_classes = NULL;
                        status = MIR_LOWER_OUT_OF_MEMORY;
                        break;
                    }
                    memcpy(out_instruction.argument_sizes, instruction->argument_sizes, instruction->argument_count * sizeof(*out_instruction.argument_sizes));
                    memcpy(out_instruction.argument_classes, instruction->argument_classes, instruction->argument_count * 2 * sizeof(*out_instruction.argument_classes));
                }
                out_instruction.return_size = instruction->return_size;
                out_instruction.return_classes[0] = instruction->return_classes[0];
                out_instruction.return_classes[1] = instruction->return_classes[1];
                out_instruction.return_memory = instruction->return_memory;
                out_instruction.op = instruction->op == IR_INDIRECT_CALL ? MIR_INDIRECT_CALL : MIR_CALL;
                if (instruction->op == IR_INDIRECT_CALL)
                    out_instruction.source1 = use_temp(&map, instruction->source1);
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.destination = destination;
                out_instruction.function_id = instruction->function_id;
                out_instruction.name = copy_string(instruction->name);
                out_instruction.arguments = arguments;
                out_instruction.argument_count = instruction->argument_count;
                if (instruction->name && !out_instruction.name)
                    status = MIR_LOWER_OUT_OF_MEMORY;
                break;
            }
            case IR_LABEL:
                continue;
            case IR_JUMP: {
                int target = block_for_label(function, cfg_function, instruction->label);
                if (target < 0){
                    status = MIR_LOWER_INVALID_IR;
                    break;
                }
                out_instruction.op = MIR_JUMP;
                out_instruction.label_id = target;
                break;
            }
            case IR_BRANCH: {
                int target = block_for_label(function, cfg_function, instruction->label);
                if (target < 0){
                    status = MIR_LOWER_INVALID_IR;
                    break;
                }
                source1 = use_temp(&map, instruction->source1);
                out_instruction.op = MIR_BRANCH;
                out_instruction.source1 = source1;
                out_instruction.label_id = target;
                break;
            }
            case IR_RETURN:
                source1 = use_temp(&map, instruction->source1);
                out_instruction.op = MIR_RETURN;
                out_instruction.kind = kind_of(ir_kind_of(instruction));
                out_instruction.source1 = source1;
                break;
            default:
                status = MIR_LOWER_INVALID_IR;
                break;
            }
            if (status == MIR_LOWER_OK && map.status == MIR_LOWER_OK){
                status = append_instruction(block, &out_instruction);
                if (status != MIR_LOWER_OK){
                    free(out_instruction.name);
                    free(out_instruction.arguments);
                }
            } else if (map.status != MIR_LOWER_OK){
                status = map.status;
                free(out_instruction.name);
                free(out_instruction.arguments);
            } else {
                free(out_instruction.name);
                free(out_instruction.arguments);
            }
        }
        if (status == MIR_LOWER_OK){
            int terminated = block->instruction_count && (block->instructions[block->instruction_count - 1].op == MIR_JUMP ||
                block->instructions[block->instruction_count - 1].op == MIR_BRANCH ||
                block->instructions[block->instruction_count - 1].op == MIR_RETURN);
            if (!terminated){
                if (b + 1 >= cfg_function->block_count){
                    status = MIR_LOWER_INVALID_IR;
                } else {
                    MirInstruction jump = base_instruction(NULL);
                    jump.op = MIR_JUMP;
                    jump.label_id = (int)b + 1;
                    status = append_instruction(block, &jump);
                }
            }
        }
    }
    free(map.temps);
    free(map.vregs);
    if (status != MIR_LOWER_OK)
        return status;
    size_t position = 0;
    for (size_t b = 0; b < out->block_count; b++){
        MirBasicBlock *block = &out->blocks[b];
        block->start_index = position;
        position += block->instruction_count;
        block->end_index = position;
        const MirInstruction *terminator = &block->instructions[block->instruction_count - 1];
        size_t successor_count = 0;
        int successors[2];
        if (terminator->op == MIR_JUMP){
            successors[successor_count++] = terminator->label_id;
        } else if (terminator->op == MIR_BRANCH){
            successors[successor_count++] = terminator->label_id;
            if ((int)b + 1 != terminator->label_id)
                successors[successor_count++] = (int)b + 1;
        }
        if (successor_count){
            block->successor_ids = malloc(successor_count * sizeof(*block->successor_ids));
            if (!block->successor_ids)
                return MIR_LOWER_OUT_OF_MEMORY;
            memcpy(block->successor_ids, successors, successor_count * sizeof(*successors));
            block->successor_count = successor_count;
        }
    }
    for (size_t b = 0; b < out->block_count; b++){
        MirBasicBlock *block = &out->blocks[b];
        for (size_t s = 0; s < block->successor_count; s++){
            int target = block->successor_ids[s];
            MirBasicBlock *target_block = &out->blocks[target];
            int *next = realloc(target_block->predecessor_ids, (target_block->predecessor_count + 1) * sizeof(*next));
            if (!next)
                return MIR_LOWER_OUT_OF_MEMORY;
            target_block->predecessor_ids = next;
            target_block->predecessor_ids[target_block->predecessor_count++] = (int)b;
        }
    }
    return MIR_LOWER_OK;
}
MirLowerStatus mir_lower(const IrModule *module, MirModule **out_module){
    if (out_module)
        *out_module = NULL;
    if (!module || !out_module)
        return MIR_LOWER_INVALID_MODULE;
    IrValidateStatus validated = ir_validate(module);
    if (validated == IR_VALID_OUT_OF_MEMORY)
        return MIR_LOWER_OUT_OF_MEMORY;
    if (validated != IR_VALID_OK)
        return MIR_LOWER_INVALID_IR;
    IrCfg *cfg = NULL;
    IrCfgStatus cfg_status = ir_cfg_build(module, &cfg);
    if (cfg_status == IR_CFG_OUT_OF_MEMORY)
        return MIR_LOWER_OUT_OF_MEMORY;
    if (cfg_status != IR_CFG_OK)
        return MIR_LOWER_INVALID_IR;
    MirModule *result = calloc(1, sizeof(*result));
    if (!result){
        ir_cfg_free(cfg);
        return MIR_LOWER_OUT_OF_MEMORY;
    }
    if (module->function_count){
        if (module->function_count > SIZE_MAX / sizeof(*result->functions)){
            free(result);
            ir_cfg_free(cfg);
            return MIR_LOWER_OUT_OF_MEMORY;
        }
        result->functions = calloc(module->function_count, sizeof(*result->functions));
        if (!result->functions){
            free(result);
            ir_cfg_free(cfg);
            return MIR_LOWER_OUT_OF_MEMORY;
        }
        result->function_count = module->function_count;
    }
    if (module->string_count){
        result->strings = calloc(module->string_count, sizeof(*result->strings));
        result->string_lengths = malloc(module->string_count * sizeof(*result->string_lengths));
        if (!result->strings || !result->string_lengths){
            mir_module_free(result);
            ir_cfg_free(cfg);
            return MIR_LOWER_OUT_OF_MEMORY;
        }
        result->string_count = module->string_count;
        for (size_t i = 0; i < module->string_count; i++){
            result->strings[i] = malloc(module->string_lengths[i] ? module->string_lengths[i] : 1);
            if (!result->strings[i]){
                mir_module_free(result);
                ir_cfg_free(cfg);
                return MIR_LOWER_OUT_OF_MEMORY;
            }
            memcpy(result->strings[i], module->strings[i], module->string_lengths[i]);
            result->string_lengths[i] = module->string_lengths[i];
        }
    }
    for (size_t i = 0; i < module->function_count; i++){
        const IrCfgFunction *cfg_function = ir_cfg_find_function(cfg, module->functions[i].id);
        if (!cfg_function){
            mir_module_free(result);
            ir_cfg_free(cfg);
            return MIR_LOWER_INVALID_IR;
        }
        MirLowerStatus status = convert_function(&module->functions[i], cfg_function, &result->functions[i]);
        if (status != MIR_LOWER_OK){
            mir_module_free(result);
            ir_cfg_free(cfg);
            return status;
        }
    }
    ir_cfg_free(cfg);
    MirValidateStatus mir_validated = mir_validate(result);
    if (mir_validated == MIR_VALID_OUT_OF_MEMORY){
        mir_module_free(result);
        return MIR_LOWER_OUT_OF_MEMORY;
    }
    if (mir_validated != MIR_VALID_OK){
        mir_module_free(result);
        return MIR_LOWER_INVALID_IR;
    }
    *out_module = result;
    return MIR_LOWER_OK;
}
const char *mir_lower_status_string(MirLowerStatus status){
    switch (status){
    case MIR_LOWER_OK: return "ok";
    case MIR_LOWER_INVALID_MODULE: return "invalid module";
    case MIR_LOWER_INVALID_IR: return "invalid IR";
    case MIR_LOWER_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
