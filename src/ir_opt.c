/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ir_opt.h"
#include "ir_validate.h"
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
static IrInstruction *clone_instruction(const IrInstruction *instruction){
    IrInstruction *copy = malloc(sizeof(*copy));
    if (!copy)
        return NULL;
    *copy = *instruction;
    copy->name = NULL;
    copy->arguments = NULL;
    if (instruction->name){
        copy->name = copy_string(instruction->name);
        if (!copy->name){
            free(copy);
            return NULL;
        }
    }
    if (instruction->argument_count){
        copy->arguments = malloc(instruction->argument_count * sizeof(*copy->arguments));
        if (!copy->arguments){
            free(copy->name);
            free(copy);
            return NULL;
        }
        memcpy(copy->arguments, instruction->arguments, instruction->argument_count * sizeof(*copy->arguments));
    }
    return copy;
}
static void free_function_contents(IrFunction *function){
    free(function->name);
    if (function->parameters){
        for (size_t i = 0; i < function->parameter_count; i++)
            free(function->parameters[i]);
        free(function->parameters);
    }
    free(function->parameter_ids);
    free(function->captures);
    for (size_t i = 0; i < function->instruction_count; i++){
        free(function->instructions[i].name);
        free(function->instructions[i].arguments);
    }
    free(function->instructions);
}
static IrFunction *clone_function(const IrFunction *input){
    IrFunction *copy = calloc(1, sizeof(*copy));
    if (!copy)
        return NULL;
    copy->id = input->id;
    copy->lexical_parent_id = input->lexical_parent_id;
    copy->name = copy_string(input->name);
    copy->parameter_count = input->parameter_count;
    copy->capture_count = input->capture_count;
    if (!copy->name)
        goto fail;
    if (input->parameter_count){
        copy->parameters = calloc(input->parameter_count, sizeof(*copy->parameters));
        copy->parameter_ids = malloc(input->parameter_count * sizeof(*copy->parameter_ids));
        if (!copy->parameters || !copy->parameter_ids)
            goto fail;
        memcpy(copy->parameter_ids, input->parameter_ids, input->parameter_count * sizeof(*copy->parameter_ids));
        for (size_t i = 0; i < input->parameter_count; i++){
            copy->parameters[i] = copy_string(input->parameters[i]);
            if (!copy->parameters[i])
                goto fail;
        }
    }
    if (input->capture_count){
        copy->captures = malloc(input->capture_count * sizeof(*copy->captures));
        if (!copy->captures)
            goto fail;
        memcpy(copy->captures, input->captures, input->capture_count * sizeof(*copy->captures));
    }
    if (input->instruction_count){
        copy->instructions = calloc(input->instruction_count, sizeof(*copy->instructions));
        if (!copy->instructions)
            goto fail;
        copy->instruction_count = input->instruction_count;
        for (size_t i = 0; i < input->instruction_count; i++){
            IrInstruction *cloned = clone_instruction(&input->instructions[i]);
            if (!cloned)
                goto fail;
            copy->instructions[i] = *cloned;
            free(cloned);
        }
    }
    return copy;
fail:
    free_function_contents(copy);
    free(copy);
    return NULL;
}
static IrModule *clone_module(const IrModule *input){
    IrModule *copy = ir_module_new();
    if (!copy)
        return NULL;
    if (input->function_count){
        copy->functions = calloc(input->function_count, sizeof(*copy->functions));
        if (!copy->functions){
            free(copy);
            return NULL;
        }
        copy->function_count = input->function_count;
        for (size_t i = 0; i < input->function_count; i++){
            IrFunction *cloned = clone_function(&input->functions[i]);
            if (!cloned){
                ir_module_free(copy);
                return NULL;
            }
            copy->functions[i] = *cloned;
            free(cloned);
        }
    }
    return copy;
}
static IrOptStatus validate_as_opt(const IrModule *module){
    IrValidateStatus status = ir_validate(module);
    if (status == IR_VALID_OUT_OF_MEMORY)
        return IR_OPT_OUT_OF_MEMORY;
    return status == IR_VALID_OK ? IR_OPT_OK : IR_OPT_INVALID_IR;
}
static IrOptStatus optimize_function_inplace(IrFunction *function, const IrOptOptions *options){
    (void)function;
    (void)options;
    return IR_OPT_OK;
}
IrOptOptions ir_opt_default_options(void){
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.constant_folding = 1;
    options.constant_propagation = 1;
    options.copy_propagation = 1;
    options.dead_code = 1;
    options.unreachable_code = 1;
    options.algebraic = 1;
    return options;
}
IrOptStatus ir_optimize_module(const IrModule *input, const IrOptOptions *options, IrModule **result){
    if (result)
        *result = NULL;
    if (!input || !result)
        return IR_OPT_INVALID_MODULE;
    IrOptStatus status = validate_as_opt(input);
    if (status != IR_OPT_OK)
        return status;
    IrModule *copy = clone_module(input);
    if (!copy)
        return IR_OPT_OUT_OF_MEMORY;
    IrOptOptions defaults = ir_opt_default_options();
    const IrOptOptions *active = options ? options : &defaults;
    for (size_t i = 0; i < copy->function_count && status == IR_OPT_OK; i++)
        status = optimize_function_inplace(&copy->functions[i], active);
    if (status == IR_OPT_OK)
        status = validate_as_opt(copy);
    if (status != IR_OPT_OK){
        ir_module_free(copy);
        return status;
    }
    *result = copy;
    return IR_OPT_OK;
}
IrOptStatus ir_optimize_function(const IrFunction *input, const IrOptOptions *options, IrFunction **result){
    if (result)
        *result = NULL;
    if (!input || !result)
        return IR_OPT_INVALID_MODULE;
    IrFunction *copy = clone_function(input);
    if (!copy)
        return IR_OPT_OUT_OF_MEMORY;
    IrModule wrapper;
    memset(&wrapper, 0, sizeof(wrapper));
    wrapper.functions = copy;
    wrapper.function_count = 1;
    IrOptStatus status = validate_as_opt(&wrapper);
    IrOptOptions defaults = ir_opt_default_options();
    const IrOptOptions *active = options ? options : &defaults;
    if (status == IR_OPT_OK)
        status = optimize_function_inplace(copy, active);
    if (status == IR_OPT_OK)
        status = validate_as_opt(&wrapper);
    if (status != IR_OPT_OK){
        free_function_contents(copy);
        free(copy);
        return status;
    }
    *result = copy;
    return IR_OPT_OK;
}
const char *ir_opt_status_string(IrOptStatus status){
    switch (status){
    case IR_OPT_OK: return "ok";
    case IR_OPT_INVALID_MODULE: return "invalid module";
    case IR_OPT_INVALID_IR: return "invalid IR";
    case IR_OPT_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
