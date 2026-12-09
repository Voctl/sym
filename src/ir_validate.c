/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ir_validate.h"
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
    for (size_t i = 0; i < module->function_count; i++){
        if (&module->functions[i] == function)
            continue;
        if (module->functions[i].name && strcmp(module->functions[i].name, function->name) == 0)
            return IR_VALID_INVALID_FUNCTION;
    }
    return IR_VALID_OK;
}
static int is_valid_binary_op(BinaryOp op){
    return op >= BINARY_ADD && op <= BINARY_OR;
}
static int is_valid_unary_op(UnaryOp op){
    return op >= UNARY_POSITIVE && op <= UNARY_NOT;
}
static IrValidateStatus validate_instructions(const IrFunction *function){
    if (function->instruction_count && !function->instructions)
        return IR_VALID_INVALID_FUNCTION;
    if (!function->instruction_count)
        return IR_VALID_INVALID_RESULT_SLOT;
    const IrInstruction *first = &function->instructions[0];
    if (first->op != IR_CONST || first->destination != 0 || first->constant_value != 0.0)
        return IR_VALID_INVALID_RESULT_SLOT;
    for (size_t i = 0; i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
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
            if (instruction->destination < 0 || !instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_INSTRUCTION;
            break;
        case IR_STORE:
            if (instruction->source1 < 0 || !instruction->name || !instruction->name[0])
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
        case IR_CALL:
            if (!instruction->name || !instruction->name[0])
                return IR_VALID_INVALID_CALL;
            if (instruction->destination < 0)
                return IR_VALID_INVALID_INSTRUCTION;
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
        default:
            return IR_VALID_INVALID_INSTRUCTION;
        }
    }
    return IR_VALID_OK;
}
static IrValidateStatus validate_labels(const IrFunction *function){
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
            status = IR_VALID_DUPLICATE_LABEL;
            break;
        }
    }
    for (size_t i = 0; status == IR_VALID_OK && i < function->instruction_count; i++){
        const IrInstruction *instruction = &function->instructions[i];
        if ((instruction->op == IR_JUMP || instruction->op == IR_BRANCH) && !find_label(labels, label_count, instruction->label))
            status = IR_VALID_UNDEFINED_LABEL;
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
static IrValidateStatus validate_control_flow(const IrFunction *function){
    size_t count = function->instruction_count;
    if (!count)
        return IR_VALID_INVALID_RETURN;
    const IrInstruction *last = &function->instructions[count - 1];
    if (last->op != IR_RETURN && last->op != IR_JUMP)
        return IR_VALID_INVALID_RETURN;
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
IrValidateStatus ir_validate(const IrModule *module){
    if (!module)
        return IR_VALID_INVALID_MODULE;
    if (module->function_count && !module->functions)
        return IR_VALID_INVALID_MODULE;
    for (size_t i = 0; i < module->function_count; i++){
        IrValidateStatus status = validate_function_metadata(module, &module->functions[i]);
        if (status != IR_VALID_OK)
            return status;
        status = validate_instructions(&module->functions[i]);
        if (status != IR_VALID_OK)
            return status;
        status = validate_labels(&module->functions[i]);
        if (status != IR_VALID_OK)
            return status;
        status = validate_control_flow(&module->functions[i]);
        if (status != IR_VALID_OK)
            return status;
    }
    return IR_VALID_OK;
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
    }
    return "invalid module";
}
