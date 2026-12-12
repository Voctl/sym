/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include "mir.h"
static void instruction_free(MirInstruction *instruction){
    free(instruction->name);
    free(instruction->arguments);
    free(instruction->argument_sizes);
    free(instruction->argument_classes);
}
static void block_free(MirBasicBlock *block){
    for (size_t i = 0; i < block->instruction_count; i++)
        instruction_free(&block->instructions[i]);
    free(block->instructions);
    free(block->successor_ids);
    free(block->predecessor_ids);
}
static void function_free(MirFunction *function){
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
    for (size_t i = 0; i < function->block_count; i++)
        block_free(&function->blocks[i]);
    free(function->blocks);
}
void mir_module_free(MirModule *module){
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
static const char *kind_name(MirValueKind kind){
    return kind == MIR_VALUE_INT ? "int" : kind == MIR_VALUE_BOOL ? "bool" : "float";
}
static void print_instruction(FILE *stream, const MirInstruction *instruction){
    const char *name = instruction->name ? instruction->name : "?";
    switch (instruction->op){
    case MIR_CONST_INT:
        fprintf(stream, "    %%%d = const_int %lld\n", instruction->destination, (long long)instruction->int_value);
        break;
    case MIR_CONST_FLOAT:
        fprintf(stream, "    %%%d = const_float %.17g\n", instruction->destination, instruction->float_value);
        break;
    case MIR_MOV:
        fprintf(stream, "    %%%d = mov %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_LOAD:
        fprintf(stream, "    %%%d = load.slot%d\n", instruction->destination, instruction->slot_id);
        break;
    case MIR_STORE:
        fprintf(stream, "    store.slot%d, %%%d\n", instruction->slot_id, instruction->source1);
        break;
    case MIR_NEG:
        fprintf(stream, "    %%%d = neg_%s %%%d\n", instruction->destination, kind_name(instruction->kind), instruction->source1);
        break;
    case MIR_NOT:
        fprintf(stream, "    %%%d = not_%s %%%d\n", instruction->destination, kind_name(instruction->kind), instruction->source1);
        break;
    case MIR_ADD:
    case MIR_SUB:
    case MIR_MUL:
    case MIR_DIV:
    case MIR_MOD:
    case MIR_POW: {
        const char *symbol = instruction->op == MIR_ADD ? "add" : instruction->op == MIR_SUB ? "sub" :
            instruction->op == MIR_MUL ? "mul" : instruction->op == MIR_DIV ? "div" : instruction->op == MIR_MOD ? "mod" : "pow";
        fprintf(stream, "    %%%d = %s_%s %%%d, %%%d\n", instruction->destination, symbol, kind_name(instruction->kind), instruction->source1, instruction->source2);
        break;
    }
    case MIR_CMP: {
        const char *symbol = "?";
        switch (instruction->binary_op){
        case BINARY_EQ: symbol = "=="; break;
        case BINARY_NE: symbol = "!="; break;
        case BINARY_LT: symbol = "<"; break;
        case BINARY_LE: symbol = "<="; break;
        case BINARY_GT: symbol = ">"; break;
        case BINARY_GE: symbol = ">="; break;
        default: break;
        }
        fprintf(stream, "    %%%d = cmp_%s %%%d, %%%d\n", instruction->destination, symbol, instruction->source1, instruction->source2);
        break;
    }
    case MIR_AND:
    case MIR_OR:
        fprintf(stream, "    %%%d = %s_%s %%%d, %%%d\n", instruction->destination,
            instruction->op == MIR_AND ? "and" : "or", kind_name(instruction->kind), instruction->source1, instruction->source2);
        break;
    case MIR_ADDR:
        fprintf(stream, "    %%%d = addr slot%d\n", instruction->destination, instruction->slot_id);
        break;
    case MIR_LOAD_MEM:
        fprintf(stream, "    %%%d = load_mem %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_STORE_MEM:
        fprintf(stream, "    store_mem %%%d, %%%d\n", instruction->source1, instruction->source2);
        break;
    case MIR_TRUNC:
        fprintf(stream, "    %%%d = trunc %%%d (%lld)\n", instruction->destination, instruction->source1, (long long)instruction->int_value);
        break;
    case MIR_TRUNC32:
        fprintf(stream, "    %%%d = trunc32 %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_BTOI:
        fprintf(stream, "    %%%d = btoi %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_ITOB:
        fprintf(stream, "    %%%d = itob %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_FTOI:
        fprintf(stream, "    %%%d = ftoi %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_ITOF:
        fprintf(stream, "    %%%d = itof %%%d\n", instruction->destination, instruction->source1);
        break;
    case MIR_CALL: {
        if (instruction->function_id >= 0)
            fprintf(stream, "    %%%d = call %s#%d(", instruction->destination, name, instruction->function_id);
        else
            fprintf(stream, "    %%%d = call %s(", instruction->destination, name);
        for (size_t i = 0; i < instruction->argument_count; i++)
            fprintf(stream, "%s%%%d", i ? ", " : "", instruction->arguments ? instruction->arguments[i] : -1);
        fputs(")\n", stream);
        break;
    }
    case MIR_FUNC_ADDR:
        fprintf(stream, "    %%%d = func_addr %s#%d\n", instruction->destination, name, instruction->function_id);
        break;
    case MIR_INDIRECT_CALL: {
        fprintf(stream, "    %%%d = indirect_call %%%d(", instruction->destination, instruction->source1);
        for (size_t i = 0; i < instruction->argument_count; i++)
            fprintf(stream, "%s%%%d", i ? ", " : "", instruction->arguments ? instruction->arguments[i] : -1);
        fputs(")\n", stream);
        break;
    }
    case MIR_STR_ADDR:
        fprintf(stream, "    %%%d = str_addr %lld\n", instruction->destination, (long long)instruction->int_value);
        break;
    case MIR_PHI:
        fprintf(stream, "    %%%d = phi", instruction->destination);
        for (size_t i = 0; i < instruction->argument_count; i++)
            fprintf(stream, "%s %%%d", i ? "," : "", instruction->arguments ? instruction->arguments[i] : -1);
        fputs("\n", stream);
        break;
    case MIR_JUMP:
        fprintf(stream, "    jump b%d\n", instruction->label_id);
        break;
    case MIR_BRANCH:
        fprintf(stream, "    branch %%%d, b%d\n", instruction->source1, instruction->label_id);
        break;
    case MIR_RETURN:
        fprintf(stream, "    return %%%d\n", instruction->source1);
        break;
    }
}
void mir_print(FILE *stream, const MirModule *module){
    if (!stream || !module)
        return;
    for (size_t f = 0; f < module->function_count; f++){
        const MirFunction *function = &module->functions[f];
        fprintf(stream, "function %s#%d(", function->name ? function->name : "?", function->id);
        if (function->parameters){
            for (size_t i = 0; i < function->parameter_count; i++)
                fprintf(stream, "%s%s#%d:%s", i ? ", " : "", function->parameters[i].name ? function->parameters[i].name : "?", function->parameters[i].vreg, kind_name(function->parameters[i].kind));
        }
        fprintf(stream, ") -> %s:\n", kind_name(function->return_kind));
        for (size_t b = 0; b < function->block_count; b++){
            fprintf(stream, "block b%zu:\n", b);
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++)
                print_instruction(stream, &function->blocks[b].instructions[i]);
        }
    }
}
