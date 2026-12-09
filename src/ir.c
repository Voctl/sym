/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include "ir.h"
static void instruction_free(IrInstruction *instruction){
    free(instruction->name);
    free(instruction->arguments);
}
static void function_free(IrFunction *function){
    free(function->name);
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
    free(module);
}
