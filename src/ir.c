/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include "ir.h"
static const char *unary_symbol(UnaryOp op){
    switch (op){
    case UNARY_POSITIVE: return "+";
    case UNARY_NEGATIVE: return "-";
    case UNARY_NOT: return "!";
    case UNARY_DEREF: return "*";
    case UNARY_ADDR: return "&";
    }
    return "?";
}
static const char *binary_symbol(BinaryOp op){
    switch (op){
    case BINARY_ADD: return "+";
    case BINARY_SUB: return "-";
    case BINARY_MUL: return "*";
    case BINARY_DIV: return "/";
    case BINARY_POW: return "^";
    case BINARY_EQ: return "==";
    case BINARY_NE: return "!=";
    case BINARY_LT: return "<";
    case BINARY_LE: return "<=";
    case BINARY_GT: return ">";
    case BINARY_GE: return ">=";
    case BINARY_AND: return "&&";
    case BINARY_OR: return "||";
    case BINARY_MOD: return "%";
    }
    return "?";
}
static void print_instruction(FILE *stream, const IrInstruction *instruction){
    switch (instruction->op){
    case IR_CONST:
        if (instruction->is_int)
            fprintf(stream, "    %%%d = const_int %lld\n", instruction->destination, (long long)instruction->int_value);
        else
            fprintf(stream, "    %%%d = const %.17g\n", instruction->destination, instruction->constant_value);
        break;
    case IR_LOAD:
        fprintf(stream, "    %%%d = load %s#%d\n", instruction->destination, instruction->name ? instruction->name : "?", instruction->variable_id);
        break;
    case IR_STORE:
        fprintf(stream, "    store %s#%d, %%%d\n", instruction->name ? instruction->name : "?", instruction->variable_id, instruction->source1);
        break;
    case IR_DECLARE:
        fprintf(stream, "    declare %s#%d, %%%d\n", instruction->name ? instruction->name : "?", instruction->variable_id, instruction->source1);
        break;
    case IR_UNARY:
        fprintf(stream, "    %%%d = %s %%%d\n", instruction->destination, unary_symbol(instruction->unary_op), instruction->source1);
        break;
    case IR_BINARY:
        fprintf(stream, "    %%%d = %s %%%d, %%%d\n", instruction->destination, binary_symbol(instruction->binary_op), instruction->source1, instruction->source2);
        break;
    case IR_CALL: {
        if (instruction->function_id >= 0)
            fprintf(stream, "    %%%d = call %s#%d(", instruction->destination, instruction->name ? instruction->name : "?", instruction->function_id);
        else
            fprintf(stream, "    %%%d = call %s(", instruction->destination, instruction->name ? instruction->name : "?");
        for (size_t i = 0; i < instruction->argument_count; i++)
            fprintf(stream, "%s%%%d", i ? ", " : "", instruction->arguments ? instruction->arguments[i] : -1);
        fputs(")\n", stream);
        break;
    }
    case IR_LABEL:
        fprintf(stream, "L%d:\n", instruction->label);
        break;
    case IR_JUMP:
        fprintf(stream, "    jump L%d\n", instruction->label);
        break;
    case IR_BRANCH:
        fprintf(stream, "    branch %%%d, L%d\n", instruction->source1, instruction->label);
        break;
    case IR_RETURN:
        fprintf(stream, "    return %%%d\n", instruction->source1);
        break;
    case IR_MOV:
        fprintf(stream, "    %%%d = mov %%%d\n", instruction->destination, instruction->source1);
        break;
    case IR_ADDR:
        fprintf(stream, "    %%%d = addr %s#%d\n", instruction->destination, instruction->name ? instruction->name : "?", instruction->variable_id);
        break;
    case IR_LOAD_MEM:
        fprintf(stream, "    %%%d = load_mem %%%d\n", instruction->destination, instruction->source1);
        break;
    case IR_STORE_MEM:
        fprintf(stream, "    store_mem %%%d, %%%d\n", instruction->source1, instruction->source2);
        break;
    case IR_TRUNC:
        fprintf(stream, "    %%%d = trunc %%%d (%lld)\n", instruction->destination, instruction->source1, (long long)instruction->int_value);
        break;
    case IR_TRUNC32:
        fprintf(stream, "    %%%d = trunc32 %%%d\n", instruction->destination, instruction->source1);
        break;
    case IR_FUNC_ADDR:
        fprintf(stream, "    %%%d = func_addr %s#%d\n", instruction->destination, instruction->name ? instruction->name : "?", instruction->function_id);
        break;
    case IR_INDIRECT_CALL: {
        fprintf(stream, "    %%%d = indirect_call %%%d(", instruction->destination, instruction->source1);
        for (size_t i = 0; i < instruction->argument_count; i++)
            fprintf(stream, "%s%%%d", i ? ", " : "", instruction->arguments ? instruction->arguments[i] : -1);
        fputs(")\n", stream);
        break;
    }
    case IR_STR_ADDR:
        fprintf(stream, "    %%%d = str_addr %lld\n", instruction->destination, (long long)instruction->int_value);
        break;
    case IR_CAST:
        fprintf(stream, "    %%%d = cast%s %%%d\n", instruction->destination,
                instruction->is_int ? "_to_int" : "_to_float", instruction->source1);
        break;
    }
}
void ir_print(FILE *stream, const IrModule *module){
    if (!stream || !module)
        return;
    for (size_t f = 0; f < module->function_count; f++){
        const IrFunction *function = &module->functions[f];
        fprintf(stream, "function %s#%d(", function->name ? function->name : "?", function->id);
        if (function->parameters){
            for (size_t i = 0; i < function->parameter_count; i++)
                fprintf(stream, "%s%s", i ? ", " : "", function->parameters[i] ? function->parameters[i] : "?");
        }
        fputs("):\n", stream);
        for (size_t i = 0; i < function->instruction_count; i++)
            print_instruction(stream, &function->instructions[i]);
    }
}
static void instruction_free(IrInstruction *instruction){
    free(instruction->name);
    free(instruction->arguments);
    free(instruction->argument_sizes);
    free(instruction->argument_classes);
}
static void function_free(IrFunction *function){
    free(function->name);
    free(function->parameter_ids);
    free(function->parameter_sizes);
    free(function->parameter_kinds);
    free(function->captures);
    if (function->parameters){
        for (size_t i = 0; i < function->parameter_count; i++)
            free(function->parameters[i]);
        free(function->parameters);
    }
    for (size_t i = 0; i < function->instruction_count; i++)
        instruction_free(&function->instructions[i]);
    free(function->instructions);
}
IrModule *ir_module_new(void){
    return calloc(1, sizeof(IrModule));
}
void ir_module_free(IrModule *module){
    if (!module)
        return;
    for (size_t i = 0; i < module->function_count; i++)
        function_free(&module->functions[i]);
    free(module->functions);
    for (size_t i = 0; i < module->string_count; i++)
        free(module->strings[i]);
    free(module->strings);
    free(module->string_lengths);
    free(module);
}
