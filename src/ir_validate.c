/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ir_validate.h"
#include "eval.h"
typedef struct {
    int label;
    size_t index;
} LabelEntry;
static int compare_labels(const void *a, const void *b){
    const LabelEntry *left = a;
    const LabelEntry *right = b;
    if (left->label < right->label)
        return -1;
    if (left->label > right->label)
        return 1;
    return 0;
}
static const LabelEntry *find_label(const LabelEntry *labels, size_t count, int label){
    LabelEntry key;
    key.label = label;
    key.index = 0;
    return bsearch(&key, labels, count, sizeof(*labels), compare_labels);
}
static IrValidateStatus validate_function_metadata(const IrModule *module, const IrFunction *function){
    if (!function->name || !function->name[0])
        return IR_VALID_INVALID_FUNCTION;
    if (function->parameter_count && !function->parameters)
        return IR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->parameter_count; i++){
        const char *parameter = function->parameters[i];
        if (!parameter || !parameter[0])
            return IR_VALID_INVALID_FUNCTION;
        for (size_t j = 0; j < i; j++){
            if (strcmp(function->parameters[j], parameter) == 0)
                return IR_VALID_INVALID_FUNCTION;
        }
    }
    if (function->parameter_count && !function->parameter_ids)
        return IR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->parameter_count; i++){
        if (function->parameter_ids[i] < 0)
            return IR_VALID_INVALID_FUNCTION;
        for (size_t j = 0; j < i; j++){
            if (function->parameter_ids[j] == function->parameter_ids[i])
                return IR_VALID_INVALID_FUNCTION;
        }
    }
    if (function->id < 0)
        return IR_VALID_INVALID_FUNCTION;
    if (function->lexical_parent_id < -1)
        return IR_VALID_INVALID_FUNCTION;
    if (function->lexical_parent_id >= 0){
        int found_parent = 0;
        for (size_t i = 0; i < module->function_count; i++){
            if (module->functions[i].id == function->lexical_parent_id)
                found_parent = 1;
        }
        if (!found_parent || function->lexical_parent_id == function->id)
            return IR_VALID_INVALID_FUNCTION;
    }
    if (function->capture_count && !function->captures)
        return IR_VALID_INVALID_FUNCTION;
    for (size_t i = 0; i < function->capture_count; i++){
        const IrCapture *capture = &function->captures[i];
        if (capture->local_id < 0 || capture->function_id < 0 || capture->variable_id < 0)
            return IR_VALID_INVALID_FUNCTION;
        if (capture->function_id == function->id)
            return IR_VALID_INVALID_FUNCTION;
        int found_source = 0;
        int found_variable = 0;
        for (size_t f = 0; f < module->function_count; f++){
            const IrFunction *source = &module->functions[f];
            if (source->id != capture->function_id)
                continue;
            found_source = 1;
            if (source->parameter_ids){
                for (size_t p = 0; p < source->parameter_count; p++){
                    if (source->parameter_ids[p] == capture->variable_id)
                        found_variable = 1;
                }
            }
            if (source->instructions){
                for (size_t ins = 0; ins < source->instruction_count; ins++){
                    const IrInstruction *candidate = &source->instructions[ins];
                    if (candidate->op == IR_DECLARE && candidate->variable_id == capture->variable_id)
                        found_variable = 1;
                }
            }
            if (source->captures){
                for (size_t c = 0; c < source->capture_count; c++){
                    if (source->captures[c].local_id == capture->variable_id)
                        found_variable = 1;
                }
            }
        }
        if (!found_source || !found_variable)
            return IR_VALID_INVALID_FUNCTION;
    }
    for (size_t i = 0; i < module->function_count; i++){
        if (&module->functions[i] == function)
            continue;
        if (module->functions[i].id == function->id)
            return IR_VALID_INVALID_FUNCTION;
    }
    return IR_VALID_OK;
}
static int is_valid_binary_op(BinaryOp op){
    return op >= BINARY_ADD && op <= BINARY_MOD;
}
static int is_valid_unary_op(UnaryOp op){
    return op >= UNARY_POSITIVE && op <= UNARY_NOT;
}
static IrValidateStatus validate_instructions(const IrModule *module, const IrFunction *function, IrValidateDiagnostic *diag){
    if (function->instruction_count && !function->instructions)
        return IR_VALID_INVALID_FUNCTION;
    if (!function->instruction_count)
        return IR_VALID_INVALID_RESULT_SLOT;
    const IrInstruction *first = &function->instructions[0];
    if (first->op != IR_CONST || first->destination != 0 || first->constant_value != 0.0)
        return IR_VALID_INVALID_RESULT_SLOT;
    for (size_t i = 0; i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if (diag){
            diag->instruction_index = i;
            diag->line = instruction->line;
            diag->column = instruction->column;
        }
        switch (instruction->op){
        case IR_CONST:
            if (instruction->destination < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_MOV:
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_LOAD:
            if (instruction->destination < 0 || instruction->variable_id < 0 || !instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_STORE:
        case IR_DECLARE:
            if (instruction->source1 < 0 || instruction->variable_id < 0 || !instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_UNARY:
            if (instruction->destination < 0 || instruction->source1 < 0 || !is_valid_unary_op(instruction->unary_op))
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_BINARY:
            if (instruction->destination < 0 || instruction->source1 < 0 || instruction->source2 < 0 || !is_valid_binary_op(instruction->binary_op))
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_STR_ADDR:
            if (instruction->destination < 0 || instruction->int_value < 0 ||
                (size_t)instruction->int_value >= module->string_count)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_FUNC_ADDR:
            if (instruction->destination < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->function_id == -2){
                if (!instruction->name || !instruction->name[0])
                    return IR_VALID_INVALID_CALL;
            } else if (instruction->function_id < 0)
                return IR_VALID_INVALID_CALL;
            break;
        case IR_INDIRECT_CALL:
            if (!instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_CALL;
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->function_id != -3 && instruction->function_id != -4)
                return IR_VALID_INVALID_CALL;
            break;
        case IR_CALL:
            if (!instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_CALL;
            if (instruction->destination < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->function_id < -2)
                return IR_VALID_INVALID_CALL;
            if (instruction->function_id == -2){
                /* External C call: signature is the checker's job; the
                 * name must simply be present (checked above). */
            } else if (instruction->function_id == -1 && !eval_is_builtin_function(instruction->name))
                return IR_VALID_INVALID_CALL;
            if (instruction->function_id >= 0){
                int found = 0;
                for (size_t f = 0; f < module->function_count; f++){
                    if (module->functions[f].id == instruction->function_id)
                        found = 1;
                }
                if (!found)
                    return IR_VALID_INVALID_CALL;
            }
            if (instruction->argument_count && !instruction->arguments)
                return IR_VALID_INVALID_CALL;
            for (size_t a = 0; a < instruction->argument_count; a++){
                if (instruction->arguments[a] < 0)
                    return IR_VALID_INVALID_INSTRUCTION;
            }
            break;
        case IR_LABEL:
            if (instruction->label < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_JUMP:
            if (instruction->label < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_BRANCH:
            if (instruction->source1 < 0 || instruction->label < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_RETURN:
            if (instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_TRUNC32:
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_TRUNC:
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_ADDR:
            if (instruction->destination < 0 || instruction->variable_id < 0 || !instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_LOAD_MEM:
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_STORE_MEM:
            if (instruction->source1 < 0 || instruction->source2 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_CAST:
            if (instruction->destination < 0 || instruction->source1 < 0)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->is_int != 0 && instruction->is_int != 1)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->is_bool != 0 && instruction->is_bool != 1)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->is_int && instruction->is_bool)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->source_is_int != 0 && instruction->source_is_int != 1)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->source_is_bool != 0 && instruction->source_is_bool != 1)
                return IR_VALID_INVALID_INSTRUCTION;
            if (instruction->source_is_int && instruction->source_is_bool)
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        default:
            return IR_VALID_INVALID_INSTRUCTION;
        }
    }
    return IR_VALID_OK;
}
static IrValidateStatus validate_labels(const IrFunction *function, IrValidateDiagnostic *diag){
    size_t label_count = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_LABEL)
            label_count++;
    }
    LabelEntry *labels = NULL;
    if (label_count){
        if (label_count > SIZE_MAX / sizeof(*labels))
            return IR_VALID_OUT_OF_MEMORY;
        labels = malloc(label_count * sizeof(*labels));
        if (!labels)
            return IR_VALID_OUT_OF_MEMORY;
    }
    size_t next = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_LABEL){
            labels[next].label = function->instructions[i].label;
            labels[next].index = i;
            next++;
        }
    }
    if (label_count > 1)
        qsort(labels, label_count, sizeof(*labels), compare_labels);
    IrValidateStatus status = IR_VALID_OK;
    for (size_t i = 1; i < label_count; i++){
        if (labels[i].label == labels[i - 1].label){
            if (diag){
                diag->instruction_index = labels[i].index;
                diag->line = function->instructions[labels[i].index].line;
                diag->column = function->instructions[labels[i].index].column;
            }
            status = IR_VALID_DUPLICATE_LABEL;
            break;
        }
    }
    for (size_t i = 0; status == IR_VALID_OK && i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if ((instruction->op == IR_JUMP || instruction->op == IR_BRANCH) && !find_label(labels, label_count, instruction->label)){
            if (diag){
                diag->instruction_index = i;
                diag->line = instruction->line;
                diag->column = instruction->column;
            }
            status = IR_VALID_UNDEFINED_LABEL;
        }
    }
    free(labels);
    return status;
}
static LabelEntry *build_label_map(const IrFunction *function, size_t *count_out, IrValidateStatus *status_out){
    size_t label_count = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_LABEL)
            label_count++;
    }
    *count_out = label_count;
    LabelEntry *labels = NULL;
    if (label_count){
        if (label_count > SIZE_MAX / sizeof(*labels)){
            *status_out = IR_VALID_OUT_OF_MEMORY;
            return NULL;
        }
        labels = malloc(label_count * sizeof(*labels));
        if (!labels){
            *status_out = IR_VALID_OUT_OF_MEMORY;
            return NULL;
        }
    }
    size_t next = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == IR_LABEL){
            labels[next].label = function->instructions[i].label;
            labels[next].index = i;
            next++;
        }
    }
    if (label_count > 1)
        qsort(labels, label_count, sizeof(*labels), compare_labels);
    *status_out = IR_VALID_OK;
    return labels;
}
static size_t instruction_successors(const IrFunction *function, const LabelEntry *labels, size_t label_count, size_t index, size_t successors[2]){
    const IrInstruction *instruction = &function->instructions[index];
    if (instruction->op == IR_RETURN)
        return 0;
    if (instruction->op == IR_JUMP){
        const LabelEntry *target = find_label(labels, label_count, instruction->label);
        if (!target)
            return 0;
        successors[0] = target->index;
        return 1;
    }
    if (instruction->op == IR_BRANCH){
        const LabelEntry *target = find_label(labels, label_count, instruction->label);
        size_t count = 0;
        if (target)
            successors[count++] = target->index;
        if (index + 1 < function->instruction_count)
            successors[count++] = index + 1;
        return count;
    }
    if (index + 1 < function->instruction_count){
        successors[0] = index + 1;
        return 1;
    }
    return 0;
}
static IrValidateStatus compute_reachable(const IrFunction *function, const LabelEntry *labels, size_t label_count, unsigned char **reachable_out){
    size_t count = function->instruction_count;
    *reachable_out = NULL;
    if (!count)
        return IR_VALID_OK;
    if (count > SIZE_MAX / sizeof(size_t))
        return IR_VALID_OUT_OF_MEMORY;
    size_t *stack = malloc(count * sizeof(*stack));
    unsigned char *reachable = calloc(count, sizeof(*reachable));
    if (!stack || !reachable){
        free(stack);
        free(reachable);
        return IR_VALID_OUT_OF_MEMORY;
    }
    size_t depth = 0;
    stack[depth++] = 0;
    reachable[0] = 1;
    while (depth){
        size_t index = stack[--depth];
        size_t successors[2];
        size_t successor_count = instruction_successors(function, labels, label_count, index, successors);
        for (size_t i = 0; i < successor_count; i++){
            if (!reachable[successors[i]]){
                reachable[successors[i]] = 1;
                stack[depth++] = successors[i];
            }
        }
    }
    free(stack);
    *reachable_out = reachable;
    return IR_VALID_OK;
}
static IrValidateStatus validate_control_flow(const IrFunction *function, IrValidateDiagnostic *diag){
    size_t count = function->instruction_count;
    if (!count)
        return IR_VALID_INVALID_RETURN;
    const IrInstruction *last = &function->instructions[count - 1];
    if (last->op != IR_RETURN && last->op != IR_JUMP){
        if (diag){
            diag->instruction_index = count - 1;
            diag->line = last->line;
            diag->column = last->column;
        }
        return IR_VALID_INVALID_RETURN;
    }
    size_t label_count = 0;
    IrValidateStatus status = IR_VALID_OK;
    LabelEntry *labels = build_label_map(function, &label_count, &status);
    if (status != IR_VALID_OK)
        return status;
    unsigned char *reachable = NULL;
    status = compute_reachable(function, labels, label_count, &reachable);
    if (status != IR_VALID_OK){
        free(labels);
        return status;
    }
    int has_return = 0;
    for (size_t i = 0; i < count; i++){
        if (reachable[i] && function->instructions[i].op == IR_RETURN)
            has_return = 1;
    }
    free(reachable);
    free(labels);
    return has_return ? IR_VALID_OK : IR_VALID_INVALID_RETURN;
}
static int compare_ints(const void *a, const void *b){
    int left = *(const int *)a;
    int right = *(const int *)b;
    return (left > right) - (left < right);
}
static int temp_column(const int *ids, size_t count, int id){
    if (!count)
        return -1;
    const int *found = bsearch(&id, ids, count, sizeof(*ids), compare_ints);
    return found ? (int)(found - ids) : -1;
}
static IrValidateStatus push_temp(int **ids, size_t *count, size_t *capacity, int id){
    if (*count == *capacity){
        size_t next_capacity = *capacity ? *capacity * 2 : 16;
        if (next_capacity < *capacity || next_capacity > SIZE_MAX / sizeof(**ids))
            return IR_VALID_OUT_OF_MEMORY;
        int *next = realloc(*ids, next_capacity * sizeof(**ids));
        if (!next)
            return IR_VALID_OUT_OF_MEMORY;
        *ids = next;
        *capacity = next_capacity;
    }
    (*ids)[(*count)++] = id;
    return IR_VALID_OK;
}
static int instruction_definition(const IrInstruction *instruction){
    switch (instruction->op){
    case IR_CONST:
    case IR_MOV:
    case IR_LOAD:
    case IR_UNARY:
    case IR_BINARY:
    case IR_CALL:
    case IR_CAST:
    case IR_TRUNC32:
    case IR_ADDR:
    case IR_LOAD_MEM:
    case IR_TRUNC:
    case IR_FUNC_ADDR:
    case IR_INDIRECT_CALL:
    case IR_STR_ADDR:
        return instruction->destination;
    default:
        return -1;
    }
}
static IrValidateStatus collect_temps(const IrFunction *function, int **ids_out, size_t *count_out){
    int *ids = NULL;
    size_t count = 0;
    size_t capacity = 0;
    IrValidateStatus status = IR_VALID_OK;
    for (size_t i = 0; i < function->instruction_count && status == IR_VALID_OK; i++){
        const IrInstruction *instruction = &function->instructions[i];
        int definition = instruction_definition(instruction);
        if (definition >= 0)
            status = push_temp(&ids, &count, &capacity, definition);
        switch (instruction->op){
        case IR_MOV:
        case IR_STORE:
        case IR_DECLARE:
        case IR_UNARY:
        case IR_BRANCH:
        case IR_RETURN:
        case IR_CAST:
        case IR_TRUNC32:
        case IR_LOAD_MEM:
        case IR_TRUNC:
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source1);
            break;
        case IR_STORE_MEM:
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source1);
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source2);
            break;
        case IR_BINARY:
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source1);
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source2);
            break;
        case IR_CALL:
            for (size_t a = 0; a < instruction->argument_count && status == IR_VALID_OK; a++)
                status = push_temp(&ids, &count, &capacity, instruction->arguments[a]);
            break;
        case IR_INDIRECT_CALL:
            if (status == IR_VALID_OK)
                status = push_temp(&ids, &count, &capacity, instruction->source1);
            for (size_t a = 0; a < instruction->argument_count && status == IR_VALID_OK; a++)
                status = push_temp(&ids, &count, &capacity, instruction->arguments[a]);
            break;
        default:
            break;
        }
    }
    if (status != IR_VALID_OK){
        free(ids);
        return status;
    }
    if (count > 1)
        qsort(ids, count, sizeof(*ids), compare_ints);
    size_t unique = 0;
    for (size_t i = 0; i < count; i++){
        if (i == 0 || ids[i] != ids[i - 1])
            ids[unique++] = ids[i];
    }
    *ids_out = ids;
    *count_out = unique;
    return IR_VALID_OK;
}
/* Predecessor lists over instructions, built once so the
 * definite-assignment analyses below are O(n + edges) per
 * iteration instead of rescanning every instruction pair. */
static IrValidateStatus build_predecessors(const IrFunction *function, const LabelEntry *labels, size_t label_count,
                                           size_t **offsets_out, int **items_out){
    size_t count = function->instruction_count;
    size_t *offsets = calloc(count + 1, sizeof(*offsets));
    if (!offsets)
        return IR_VALID_OUT_OF_MEMORY;
    for (size_t i = 0; i < count; i++){
        size_t successors[2];
        size_t successor_count = instruction_successors(function, labels, label_count, i, successors);
        for (size_t s = 0; s < successor_count; s++)
            offsets[successors[s] + 1]++;
    }
    for (size_t i = 0; i < count; i++)
        offsets[i + 1] += offsets[i];
    size_t total = offsets[count];
    int *items = malloc((total ? total : 1) * sizeof(*items));
    size_t *cursor = malloc((count ? count : 1) * sizeof(*cursor));
    if (!items || !cursor){
        free(offsets);
        free(items);
        free(cursor);
        return IR_VALID_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < count; i++)
        cursor[i] = offsets[i];
    for (size_t i = 0; i < count; i++){
        size_t successors[2];
        size_t successor_count = instruction_successors(function, labels, label_count, i, successors);
        for (size_t s = 0; s < successor_count; s++)
            items[cursor[successors[s]]++] = (int)i;
    }
    free(cursor);
    *offsets_out = offsets;
    *items_out = items;
    return IR_VALID_OK;
}
static int use_is_defined(const unsigned long long *in_bits, int column){
    return (in_bits[column / 64] >> (column % 64)) & 1ULL;
}
static int use_is_defined_in(const int *ids, size_t id_count, const unsigned long long *in_bits, int id){
    int column = temp_column(ids, id_count, id);
    return column >= 0 && use_is_defined(in_bits, column);
}
static int all_uses_defined(const IrInstruction *instruction, const int *ids, size_t id_count, const unsigned long long *in_bits){
    switch (instruction->op){
    case IR_MOV:
    case IR_STORE:
    case IR_DECLARE:
    case IR_UNARY:
    case IR_BRANCH:
    case IR_RETURN:
    case IR_CAST:
    case IR_TRUNC32:
    case IR_LOAD_MEM:
    case IR_TRUNC:
        return use_is_defined_in(ids, id_count, in_bits, instruction->source1);
    case IR_STORE_MEM:
        return use_is_defined_in(ids, id_count, in_bits, instruction->source1) &&
               use_is_defined_in(ids, id_count, in_bits, instruction->source2);
    case IR_BINARY:
        return use_is_defined_in(ids, id_count, in_bits, instruction->source1) &&
               use_is_defined_in(ids, id_count, in_bits, instruction->source2);
    case IR_CALL:
        for (size_t i = 0; i < instruction->argument_count; i++){
            if (!use_is_defined_in(ids, id_count, in_bits, instruction->arguments[i]))
                return 0;
        }
        return 1;
    case IR_INDIRECT_CALL:
        if (!use_is_defined_in(ids, id_count, in_bits, instruction->source1))
            return 0;
        for (size_t i = 0; i < instruction->argument_count; i++){
            if (!use_is_defined_in(ids, id_count, in_bits, instruction->arguments[i]))
                return 0;
        }
        return 1;
    default:
        return 1;
    }
}
static IrValidateStatus validate_temporary_uses(const IrFunction *function, IrValidateDiagnostic *diag){
    size_t count = function->instruction_count;
    size_t label_count = 0;
    IrValidateStatus status = IR_VALID_OK;
    LabelEntry *labels = build_label_map(function, &label_count, &status);
    if (status != IR_VALID_OK)
        return status;
    unsigned char *reachable = NULL;
    int *ids = NULL;
    size_t id_count = 0;
    unsigned long long *in_bits = NULL;
    unsigned long long *scratch = NULL;
    size_t words = 0;
    size_t *pred_offsets = NULL;
    int *pred_items = NULL;
    status = compute_reachable(function, labels, label_count, &reachable);
    if (status == IR_VALID_OK)
        status = build_predecessors(function, labels, label_count, &pred_offsets, &pred_items);
    if (status == IR_VALID_OK)
        status = collect_temps(function, &ids, &id_count);
    if (status == IR_VALID_OK && id_count){
        words = (id_count + 63) / 64;
        if (count && words > SIZE_MAX / (count * sizeof(*in_bits))){
            status = IR_VALID_OUT_OF_MEMORY;
        } else {
            in_bits = malloc(count * words * sizeof(*in_bits));
            scratch = malloc(words * sizeof(*scratch));
            if (!in_bits || !scratch)
                status = IR_VALID_OUT_OF_MEMORY;
        }
    }
    if (status == IR_VALID_OK && id_count){
        memset(in_bits, 0xFF, count * words * sizeof(*in_bits));
        memset(in_bits, 0, words * sizeof(*in_bits));
        int changed = 1;
        while (changed){
            changed = 0;
            for (size_t i = 1; i < count; i++){
                if (!reachable[i])
                    continue;
                memset(scratch, 0xFF, words * sizeof(*scratch));
                int first = 1;
                for (size_t pp = pred_offsets[i]; pp < pred_offsets[i + 1]; pp++){
                    size_t p = (size_t)pred_items[pp];
                    if (!reachable[p])
                        continue;
                    int definition = instruction_definition(&function->instructions[p]);
                    int def_column = definition >= 0 ? temp_column(ids, id_count, definition) : -1;
                    for (size_t w = 0; w < words; w++){
                        unsigned long long pred_out = in_bits[p * words + w];
                        if (def_column >= 0 && w == (size_t)def_column / 64)
                            pred_out |= 1ULL << (def_column % 64);
                        if (first)
                            scratch[w] = pred_out;
                        else
                            scratch[w] &= pred_out;
                    }
                    first = 0;
                }
                if (first)
                    memset(scratch, 0, words * sizeof(*scratch));
                if (memcmp(scratch, &in_bits[i * words], words * sizeof(*scratch)) != 0){
                    memcpy(&in_bits[i * words], scratch, words * sizeof(*scratch));
                    changed = 1;
                }
            }
        }
        for (size_t i = 0; i < count && status == IR_VALID_OK; i++){
            if (reachable[i] && !all_uses_defined(&function->instructions[i], ids, id_count, &in_bits[i * words])){
                if (diag){
                    diag->instruction_index = i;
                    diag->line = function->instructions[i].line;
                    diag->column = function->instructions[i].column;
                }
                status = IR_VALID_UNDEFINED_TEMPORARY;
            }
        }
    }
    free(scratch);
    free(in_bits);
    free(ids);
    free(reachable);
    free(labels);
    return status;
}
static IrValidateStatus validate_variable_bindings(const IrFunction *function, IrValidateDiagnostic *diag){
    size_t count = function->instruction_count;
    size_t label_count = 0;
    IrValidateStatus status = IR_VALID_OK;
    LabelEntry *labels = build_label_map(function, &label_count, &status);
    if (status != IR_VALID_OK)
        return status;
    unsigned char *reachable = NULL;
    int *ids = NULL;
    size_t id_count = 0;
    size_t id_capacity = 0;
    unsigned long long *in_bits = NULL;
    unsigned long long *scratch = NULL;
    size_t *pred_offsets = NULL;
    int *pred_items = NULL;
    status = compute_reachable(function, labels, label_count, &reachable);
    if (status == IR_VALID_OK)
        status = build_predecessors(function, labels, label_count, &pred_offsets, &pred_items);
    for (size_t i = 0; i < function->parameter_count && status == IR_VALID_OK; i++)
        status = push_temp(&ids, &id_count, &id_capacity, function->parameter_ids[i]);
    for (size_t i = 0; i < function->capture_count && status == IR_VALID_OK; i++){
        int capture_id = function->captures[i].local_id;
        for (size_t p = 0; p < function->parameter_count && status == IR_VALID_OK; p++){
            if (function->parameter_ids[p] == capture_id)
                status = IR_VALID_INVALID_INSTRUCTION;
        }
        for (size_t j = 0; j < i && status == IR_VALID_OK; j++){
            if (function->captures[j].local_id == capture_id)
                status = IR_VALID_INVALID_INSTRUCTION;
        }
        for (size_t j = 0; j < count && status == IR_VALID_OK; j++){
            const IrInstruction *candidate = &function->instructions[j];
            if (candidate->op == IR_DECLARE && candidate->variable_id == capture_id)
                status = IR_VALID_INVALID_INSTRUCTION;
        }
        if (status == IR_VALID_OK)
            status = push_temp(&ids, &id_count, &id_capacity, capture_id);
    }
    for (size_t i = 0; i < count && status == IR_VALID_OK; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if (instruction->op != IR_LOAD && instruction->op != IR_STORE && instruction->op != IR_DECLARE)
            continue;
        if (instruction->op == IR_DECLARE){
            for (size_t p = 0; p < function->parameter_count; p++){
                if (function->parameter_ids[p] == instruction->variable_id)
                    status = IR_VALID_INVALID_INSTRUCTION;
            }
            for (size_t j = 0; j < i && status == IR_VALID_OK; j++){
                const IrInstruction *previous = &function->instructions[j];
                if (previous->op == IR_DECLARE && previous->variable_id == instruction->variable_id)
                    status = IR_VALID_INVALID_INSTRUCTION;
            }
        }
        if (status == IR_VALID_OK)
            status = push_temp(&ids, &id_count, &id_capacity, instruction->variable_id);
    }
    if (status == IR_VALID_OK && id_count > 1)
        qsort(ids, id_count, sizeof(*ids), compare_ints);
    size_t unique = 0;
    for (size_t i = 0; i < id_count; i++){
        if (i == 0 || ids[i] != ids[i - 1])
            ids[unique++] = ids[i];
    }
    id_count = unique;
    size_t words = id_count ? (id_count + 63) / 64 : 0;
    if (status == IR_VALID_OK && id_count){
        if (count && words > SIZE_MAX / (count * sizeof(*in_bits)))
            status = IR_VALID_OUT_OF_MEMORY;
        else {
            in_bits = malloc(count * words * sizeof(*in_bits));
            scratch = malloc(words * sizeof(*scratch));
            if (!in_bits || !scratch)
                status = IR_VALID_OUT_OF_MEMORY;
        }
    }
    if (status == IR_VALID_OK && id_count){
        memset(in_bits, 0xFF, count * words * sizeof(*in_bits));
        memset(in_bits, 0, words * sizeof(*in_bits));
        for (size_t p = 0; p < function->parameter_count; p++){
            int column = temp_column(ids, id_count, function->parameter_ids[p]);
            if (column >= 0)
                in_bits[column / 64] |= 1ULL << (column % 64);
        }
        for (size_t c = 0; c < function->capture_count; c++){
            int column = temp_column(ids, id_count, function->captures[c].local_id);
            if (column >= 0)
                in_bits[column / 64] |= 1ULL << (column % 64);
        }
        int changed = 1;
        while (changed){
            changed = 0;
            for (size_t i = 1; i < count; i++){
                if (!reachable[i])
                    continue;
                memset(scratch, 0xFF, words * sizeof(*scratch));
                int first = 1;
                for (size_t pp = pred_offsets[i]; pp < pred_offsets[i + 1]; pp++){
                    size_t p = (size_t)pred_items[pp];
                    if (!reachable[p])
                        continue;
                    const IrInstruction *pred = &function->instructions[p];
                    int def_column = -1;
                    if (pred->op == IR_DECLARE)
                        def_column = temp_column(ids, id_count, pred->variable_id);
                    for (size_t w = 0; w < words; w++){
                        unsigned long long pred_out = in_bits[p * words + w];
                        if (def_column >= 0 && w == (size_t)def_column / 64)
                            pred_out |= 1ULL << (def_column % 64);
                        if (first)
                            scratch[w] = pred_out;
                        else
                            scratch[w] &= pred_out;
                    }
                    first = 0;
                }
                if (first)
                    memset(scratch, 0, words * sizeof(*scratch));
                if (memcmp(scratch, &in_bits[i * words], words * sizeof(*scratch)) != 0){
                    memcpy(&in_bits[i * words], scratch, words * sizeof(*scratch));
                    changed = 1;
                }
            }
        }
        for (size_t i = 0; i < count && status == IR_VALID_OK; i++){
            const IrInstruction *instruction = &function->instructions[i];
            if (!reachable[i])
                continue;
            if (instruction->op == IR_LOAD || instruction->op == IR_STORE){
                int column = temp_column(ids, id_count, instruction->variable_id);
                if (column < 0 || !use_is_defined(&in_bits[i * words], column)){
                    if (diag){
                        diag->instruction_index = i;
                        diag->line = instruction->line;
                        diag->column = instruction->column;
                    }
                    status = IR_VALID_UNDEFINED_VARIABLE;
                }
            }
        }
    }
    free(scratch);
    free(in_bits);
    free(ids);
    free(reachable);
    free(labels);
    free(pred_offsets);
    free(pred_items);
    return status;
}

/* Kind consistency for the integer/float distinction. A kind is
 * "known" once a defining instruction or a variable access fixes it;
 * redefinition with a different kind makes it unknown rather than
 * wrong (the per-function result slot is the one temp legitimately
 * rewritten, always with the function's own return kind). Checks
 * only fire when both sides are known. */
static int ir_instruction_kind(const IrInstruction *instruction){
    return instruction->is_bool ? 2 : instruction->is_int ? 1 : 0;
}
static int ir_instruction_source_kind(const IrInstruction *instruction){
    return instruction->source_is_bool ? 2 : instruction->source_is_int ? 1 : 0;
}
static IrValidateStatus validate_kinds(const IrModule *module, const IrFunction *function, IrValidateDiagnostic *diag){
    int *ids = NULL;
    size_t id_count = 0;
    IrValidateStatus status = collect_temps(function, &ids, &id_count);
    if (status != IR_VALID_OK)
        return status;
    int *temp_kind = malloc((id_count ? id_count : 1) * sizeof(*temp_kind));
    int *var_ids = NULL;
    int *var_kind = NULL;
    size_t var_count = 0;
    size_t var_capacity = 0;
    if (!temp_kind){
        free(ids);
        return IR_VALID_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < id_count; i++)
        temp_kind[i] = -1;
    for (size_t idx = 0; idx < function->instruction_count; idx++){
        const IrInstruction *instruction = &function->instructions[idx];
        int definition = instruction_definition(instruction);
        int source_kind = -1;
        int source2_kind = -1;
        if (instruction->source1 >= 0){
            int col = temp_column(ids, id_count, instruction->source1);
            if (col >= 0)
                source_kind = temp_kind[col];
        }
        if (instruction->source2 >= 0){
            int col = temp_column(ids, id_count, instruction->source2);
            if (col >= 0)
                source2_kind = temp_kind[col];
        }
        int bad = 0;
        int ikind = ir_instruction_kind(instruction);
        switch (instruction->op){
        case IR_LOAD:
        case IR_STORE:
        case IR_DECLARE: {
            int slot = -1;
            for (size_t v = 0; v < var_count; v++){
                if (var_ids[v] == instruction->variable_id)
                    slot = (int)v;
            }
            if (slot < 0){
                if (var_count == var_capacity){
                    size_t next = var_capacity ? var_capacity * 2 : 8;
                    int *new_ids = realloc(var_ids, next * sizeof(*new_ids));
                    int *new_kinds = realloc(var_kind, next * sizeof(*new_kinds));
                    if (!new_ids || !new_kinds){
                        free(new_ids ? new_ids : var_ids);
                        free(new_kinds ? new_kinds : var_kind);
                        free(temp_kind);
                        free(ids);
                        return IR_VALID_OUT_OF_MEMORY;
                    }
                    var_ids = new_ids;
                    var_kind = new_kinds;
                    var_capacity = next;
                }
                slot = (int)var_count++;
                var_ids[slot] = instruction->variable_id;
                var_kind[slot] = ikind;
            } else if (var_kind[slot] != ikind) {
                bad = 1;
            }
            if (instruction->op == IR_LOAD)
                break;
            if (source_kind >= 0 && source_kind != ikind)
                bad = 1;
            break;
        }
        case IR_MOV:
            if (source_kind >= 0 && source_kind != ikind)
                bad = 1;
            break;
        case IR_TRUNC:
            if (ikind != 1 || (source_kind >= 0 && source_kind != 1))
                bad = 1;
            break;
        case IR_ADDR:
            if (ikind != 1)
                bad = 1;
            break;
        case IR_LOAD_MEM: {
            int addr_kind = -1;
            if (instruction->source1 >= 0){
                int col = temp_column(ids, id_count, instruction->source1);
                if (col >= 0)
                    addr_kind = temp_kind[col];
            }
            if (addr_kind >= 0 && addr_kind != 1)
                bad = 1;
            break;
        }
        case IR_STORE_MEM: {
            int addr_kind = -1;
            if (instruction->source2 >= 0){
                int col = temp_column(ids, id_count, instruction->source2);
                if (col >= 0)
                    addr_kind = temp_kind[col];
            }
            if (addr_kind >= 0 && addr_kind != 1)
                bad = 1;
            if (source_kind >= 0 && source_kind != ikind)
                bad = 1;
            break;
        }
        case IR_TRUNC32:
            if (ikind != 1)
                bad = 1;
            if (source_kind >= 0 && source_kind != 1)
                bad = 1;
            break;
        case IR_CAST:
            if (source_kind >= 0 && source_kind != ir_instruction_source_kind(instruction))
                bad = 1;
            break;
        case IR_UNARY:
            if (instruction->unary_op == UNARY_NEGATIVE){
                if (source_kind >= 0 && source_kind != ikind)
                    bad = 1;
                if (ikind == 2)
                    bad = 1;
            } else if (instruction->unary_op == UNARY_NOT){
                if (ikind != 0 && ikind != 2)
                    bad = 1;
            }
            break;
        case IR_BINARY:
            if (instruction->binary_op == BINARY_ADD || instruction->binary_op == BINARY_SUB ||
                instruction->binary_op == BINARY_MUL || instruction->binary_op == BINARY_DIV ||
                instruction->binary_op == BINARY_MOD){
                if (ikind == 2)
                    bad = 1;
                if (source_kind >= 0 && source_kind != ikind)
                    bad = 1;
                if (source2_kind >= 0 && source2_kind != ikind)
                    bad = 1;
            } else if (instruction->binary_op == BINARY_POW){
                if ((source_kind >= 0 && source_kind != 0) || (source2_kind >= 0 && source2_kind != 0))
                    bad = 1;
                if (ikind != 0)
                    bad = 1;
            } else if (instruction->binary_op == BINARY_EQ || instruction->binary_op == BINARY_NE ||
                       instruction->binary_op == BINARY_LT || instruction->binary_op == BINARY_LE ||
                       instruction->binary_op == BINARY_GT || instruction->binary_op == BINARY_GE){
                if (source_kind >= 0 && source2_kind >= 0 && source_kind != source2_kind)
                    bad = 1;
                if (ikind != 0 && ikind != 2)
                    bad = 1;
            } else if (instruction->binary_op == BINARY_AND || instruction->binary_op == BINARY_OR){
                if (ikind != 0 && ikind != 2)
                    bad = 1;
                if (source_kind >= 0 && source_kind != ikind)
                    bad = 1;
                if (source2_kind >= 0 && source2_kind != ikind)
                    bad = 1;
            }
            break;
        case IR_RETURN:
            if (source_kind >= 0 && source_kind != ikind)
                bad = 1;
            break;
        default:
            break;
        }
        if (bad){
            if (diag){
                diag->instruction_index = idx;
                diag->line = instruction->line;
                diag->column = instruction->column;
            }
            free(var_ids);
            free(var_kind);
            free(temp_kind);
            free(ids);
            (void)module;
            return IR_VALID_INVALID_INSTRUCTION;
        }
        if (definition >= 0){
            int col = temp_column(ids, id_count, definition);
            if (col >= 0){
                if (temp_kind[col] >= 0 && temp_kind[col] != ikind)
                    temp_kind[col] = -1;
                else
                    temp_kind[col] = ikind;
            }
        }
    }
    free(var_ids);
    free(var_kind);
    free(temp_kind);
    free(ids);
    return IR_VALID_OK;
}
IrValidateStatus ir_validate_diag(const IrModule *module, IrValidateDiagnostic *diagnostic){
    if (diagnostic){
        memset(diagnostic, 0, sizeof(*diagnostic));
        diagnostic->function_index = SIZE_MAX;
        diagnostic->instruction_index = SIZE_MAX;
    }
    if (!module){
        if (diagnostic)
            diagnostic->status = IR_VALID_INVALID_MODULE;
        return IR_VALID_INVALID_MODULE;
    }
    if (module->function_count && !module->functions){
        if (diagnostic)
            diagnostic->status = IR_VALID_INVALID_MODULE;
        return IR_VALID_INVALID_MODULE;
    }
    for (size_t i = 0; i < module->function_count; i++){
        if (diagnostic)
            diagnostic->function_index = i;
        IrValidateStatus status = validate_function_metadata(module, &module->functions[i]);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_instructions(module, &module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_labels(&module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_control_flow(&module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_temporary_uses(&module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_variable_bindings(&module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
        status = validate_kinds(module, &module->functions[i], diagnostic);
        if (status != IR_VALID_OK){
            if (diagnostic)
                diagnostic->status = status;
            return status;
        }
    }
    return IR_VALID_OK;
}
IrValidateStatus ir_validate(const IrModule *module){
    return ir_validate_diag(module, NULL);
}
const char *ir_validate_status_string(IrValidateStatus status){
    switch (status){
    case IR_VALID_OK: return "ok";
    case IR_VALID_INVALID_MODULE: return "invalid module";
    case IR_VALID_INVALID_FUNCTION: return "invalid function";
    case IR_VALID_INVALID_INSTRUCTION: return "invalid instruction";
    case IR_VALID_UNDEFINED_TEMPORARY: return "undefined temporary";
    case IR_VALID_DUPLICATE_LABEL: return "duplicate label";
    case IR_VALID_UNDEFINED_LABEL: return "undefined label";
    case IR_VALID_INVALID_CALL: return "invalid call";
    case IR_VALID_INVALID_RESULT_SLOT: return "invalid result slot";
    case IR_VALID_INVALID_RETURN: return "invalid return";
    case IR_VALID_OUT_OF_MEMORY: return "out of memory";
    case IR_VALID_UNDEFINED_VARIABLE: return "undefined variable";
    }
    return "invalid module";
}
