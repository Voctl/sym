/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <string.h>
#include "ir_validate.h"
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
