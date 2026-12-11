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
    copy->argument_sizes = NULL;
    copy->argument_classes = NULL;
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
    if (instruction->argument_sizes){
        copy->argument_sizes = malloc(instruction->argument_count * sizeof(*copy->argument_sizes));
        if (!copy->argument_sizes){
            free(copy->name);
            free(copy->arguments);
            free(copy);
            return NULL;
        }
        memcpy(copy->argument_sizes, instruction->argument_sizes, instruction->argument_count * sizeof(*copy->argument_sizes));
    }
    if (instruction->argument_classes){
        copy->argument_classes = malloc(instruction->argument_count * 2 * sizeof(*copy->argument_classes));
        if (!copy->argument_classes){
            free(copy->name);
            free(copy->arguments);
            free(copy->argument_sizes);
            free(copy);
            return NULL;
        }
        memcpy(copy->argument_classes, instruction->argument_classes, instruction->argument_count * 2 * sizeof(*copy->argument_classes));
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
    free(function->parameter_sizes);
    free(function->parameter_kinds);
    free(function->captures);
    for (size_t i = 0; i < function->instruction_count; i++){
        free(function->instructions[i].name);
        free(function->instructions[i].arguments);
        free(function->instructions[i].argument_sizes);
        free(function->instructions[i].argument_classes);
    }
    free(function->instructions);
}
static IrFunction *clone_function(const IrFunction *input){
    IrFunction *copy = calloc(1, sizeof(*copy));
    if (!copy)
        return NULL;
    copy->id = input->id;
    copy->lexical_parent_id = input->lexical_parent_id;
    copy->return_size = input->return_size;
    copy->return_is_aggregate = input->return_is_aggregate;
    if (input->parameter_sizes){
        copy->parameter_sizes = malloc(input->parameter_count * sizeof(*copy->parameter_sizes));
        if (!copy->parameter_sizes)
            goto fail;
        memcpy(copy->parameter_sizes, input->parameter_sizes, input->parameter_count * sizeof(*copy->parameter_sizes));
    }
    if (input->parameter_kinds){
        copy->parameter_kinds = malloc(input->parameter_count * sizeof(*copy->parameter_kinds));
        if (!copy->parameter_kinds)
            goto fail;
        memcpy(copy->parameter_kinds, input->parameter_kinds, input->parameter_count * sizeof(*copy->parameter_kinds));
    }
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
    if (input->string_count){
        copy->strings = calloc(input->string_count, sizeof(*copy->strings));
        copy->string_lengths = malloc(input->string_count * sizeof(*copy->string_lengths));
        if (!copy->strings || !copy->string_lengths){
            ir_module_free(copy);
            return NULL;
        }
        copy->string_count = input->string_count;
        for (size_t i = 0; i < input->string_count; i++){
            copy->strings[i] = malloc(input->string_lengths[i] ? input->string_lengths[i] : 1);
            if (!copy->strings[i]){
                ir_module_free(copy);
                return NULL;
            }
            memcpy(copy->strings[i], input->strings[i], input->string_lengths[i]);
            copy->string_lengths[i] = input->string_lengths[i];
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
static int compare_ints_opt(const void *a, const void *b){
    int left = *(const int *)a;
    int right = *(const int *)b;
    return (left > right) - (left < right);
}
static IrOptStatus push_id(int **ids, size_t *count, size_t *capacity, int id){
    if (*count == *capacity){
        size_t next_capacity = *capacity ? *capacity * 2 : 16;
        if (next_capacity < *capacity || next_capacity > SIZE_MAX / sizeof(**ids))
            return IR_OPT_OUT_OF_MEMORY;
        int *next = realloc(*ids, next_capacity * sizeof(**ids));
        if (!next)
            return IR_OPT_OUT_OF_MEMORY;
        *ids = next;
        *capacity = next_capacity;
    }
    (*ids)[(*count)++] = id;
    return IR_OPT_OK;
}
static int instruction_definition_opt(const IrInstruction *instruction){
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
static IrOptStatus collect_temp_ids(const IrFunction *function, int **ids_out, size_t *count_out){
    int *ids = NULL;
    size_t count = 0;
    size_t capacity = 0;
    IrOptStatus status = IR_OPT_OK;
    for (size_t i = 0; i < function->instruction_count && status == IR_OPT_OK; i++){
        const IrInstruction *instruction = &function->instructions[i];
        int definition = instruction_definition_opt(instruction);
        if (definition >= 0)
            status = push_id(&ids, &count, &capacity, definition);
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
            if (status == IR_OPT_OK)
                status = push_id(&ids, &count, &capacity, instruction->source1);
            break;
        case IR_BINARY:
        case IR_STORE_MEM:
            if (status == IR_OPT_OK)
                status = push_id(&ids, &count, &capacity, instruction->source1);
            if (status == IR_OPT_OK)
                status = push_id(&ids, &count, &capacity, instruction->source2);
            break;
        case IR_CALL:
            for (size_t a = 0; a < instruction->argument_count && status == IR_OPT_OK; a++)
                status = push_id(&ids, &count, &capacity, instruction->arguments[a]);
            break;
        case IR_INDIRECT_CALL:
            if (status == IR_OPT_OK)
                status = push_id(&ids, &count, &capacity, instruction->source1);
            for (size_t a = 0; a < instruction->argument_count && status == IR_OPT_OK; a++)
                status = push_id(&ids, &count, &capacity, instruction->arguments[a]);
            break;
        default:
            break;
        }
    }
    if (status != IR_OPT_OK){
        free(ids);
        return status;
    }
    if (count > 1)
        qsort(ids, count, sizeof(*ids), compare_ints_opt);
    size_t unique = 0;
    for (size_t i = 0; i < count; i++){
        if (i == 0 || ids[i] != ids[i - 1])
            ids[unique++] = ids[i];
    }
    *ids_out = ids;
    *count_out = unique;
    return IR_OPT_OK;
}
static int temp_column_opt(const int *ids, size_t count, int id){
    if (!count)
        return -1;
    const int *found = bsearch(&id, ids, count, sizeof(*ids), compare_ints_opt);
    return found ? (int)(found - ids) : -1;
}
static int is_block_start_opt(const IrFunction *function, size_t index){
    if (!index)
        return 1;
    const IrInstruction *current = &function->instructions[index];
    if (current->op == IR_LABEL)
        return 1;
    const IrInstruction *previous = &function->instructions[index - 1];
    return previous->op == IR_JUMP || previous->op == IR_BRANCH || previous->op == IR_RETURN;
}
static void clear_instruction_opt(IrInstruction *instruction){
    free(instruction->name);
    free(instruction->arguments);
    memset(instruction, 0, sizeof(*instruction));
    instruction->destination = -1;
    instruction->source1 = -1;
    instruction->source2 = -1;
    instruction->label = -1;
    instruction->variable_id = -1;
    instruction->function_id = -1;
}
static void turn_into_const(IrInstruction *instruction, double value){
    int destination = instruction->destination;
    clear_instruction_opt(instruction);
    instruction->op = IR_CONST;
    instruction->destination = destination;
    instruction->constant_value = value;
}
static int fold_unary_value(UnaryOp op, double value, double *result){
    switch (op){
    case UNARY_POSITIVE: *result = value; return 1;
    case UNARY_NEGATIVE: *result = -value; return 1;
    case UNARY_DEREF:
    case UNARY_ADDR:
        return 0;
    case UNARY_NOT: *result = value == 0.0 ? 1.0 : 0.0; return 1;
    }
    return 0;
}
static int fold_binary_value(BinaryOp op, double left, double right, double *result){
    double value = 0.0;
    switch (op){
    case BINARY_ADD: value = left + right; break;
    case BINARY_SUB: value = left - right; break;
    case BINARY_MUL: value = left * right; break;
    case BINARY_DIV:
        if (right == 0.0)
            return 0;
        value = left / right;
        break;
    case BINARY_POW:
        errno = 0;
        value = pow(left, right);
        if (errno == EDOM || errno == ERANGE)
            return 0;
        break;
    case BINARY_EQ: value = left == right ? 1.0 : 0.0; break;
    case BINARY_NE: value = left != right ? 1.0 : 0.0; break;
    case BINARY_LT: value = left < right ? 1.0 : 0.0; break;
    case BINARY_LE: value = left <= right ? 1.0 : 0.0; break;
    case BINARY_GT: value = left > right ? 1.0 : 0.0; break;
    case BINARY_GE: value = left >= right ? 1.0 : 0.0; break;
    case BINARY_AND: value = left != 0.0 && right != 0.0 ? 1.0 : 0.0; break;
    case BINARY_OR: value = left != 0.0 || right != 0.0 ? 1.0 : 0.0; break;
    default:
        return 0;
    }
    if (!isfinite(value))
        return 0;
    *result = value;
    return 1;
}
static IrOptStatus fold_pass(IrFunction *function){
    int *ids = NULL;
    size_t id_count = 0;
    IrOptStatus status = collect_temp_ids(function, &ids, &id_count);
    if (status != IR_OPT_OK)
        return status;
    if (!id_count){
        free(ids);
        return IR_OPT_OK;
    }
    unsigned char *is_const = calloc(id_count, sizeof(*is_const));
    double *values = calloc(id_count, sizeof(*values));
    if (!is_const || !values){
        free(is_const);
        free(values);
        free(ids);
        return IR_OPT_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->instruction_count; i++){
        IrInstruction *instruction = &function->instructions[i];
        if (is_block_start_opt(function, i))
            memset(is_const, 0, id_count * sizeof(*is_const));
        int definition = instruction_definition_opt(instruction);
        int def_column = definition >= 0 ? temp_column_opt(ids, id_count, definition) : -1;
        if (instruction->op == IR_UNARY && !instruction->is_int && !instruction->is_bool){
            int source_column = temp_column_opt(ids, id_count, instruction->source1);
            double value = 0.0;
            if (source_column >= 0 && is_const[source_column] && fold_unary_value(instruction->unary_op, values[source_column], &value)){
                turn_into_const(instruction, value);
                if (def_column >= 0){
                    is_const[def_column] = 1;
                    values[def_column] = value;
                }
                continue;
            }
        } else if (instruction->op == IR_BINARY && !instruction->is_int && !instruction->is_bool){
            int left_column = temp_column_opt(ids, id_count, instruction->source1);
            int right_column = temp_column_opt(ids, id_count, instruction->source2);
            double value = 0.0;
            if (left_column >= 0 && right_column >= 0 && is_const[left_column] && is_const[right_column] &&
                fold_binary_value(instruction->binary_op, values[left_column], values[right_column], &value)){
                turn_into_const(instruction, value);
                if (def_column >= 0){
                    is_const[def_column] = 1;
                    values[def_column] = value;
                }
                continue;
            }
        } else if (instruction->op == IR_MOV && !instruction->is_int && !instruction->is_bool){
            int source_column = temp_column_opt(ids, id_count, instruction->source1);
            if (source_column >= 0 && is_const[source_column]){
                double value = values[source_column];
                turn_into_const(instruction, value);
                if (def_column >= 0){
                    is_const[def_column] = 1;
                    values[def_column] = value;
                }
                continue;
            }
        }
        if (instruction->op == IR_CONST && !instruction->is_int && !instruction->is_bool){
            if (def_column >= 0){
                is_const[def_column] = 1;
                values[def_column] = instruction->constant_value;
            }
        } else if (def_column >= 0){
            is_const[def_column] = 0;
        }
    }
    free(values);
    free(is_const);
    free(ids);
    return IR_OPT_OK;
}
static void replace_const_use(int *field, const int *ids, size_t id_count, const unsigned char *is_const, const double *values){
    int column = temp_column_opt(ids, id_count, *field);
    if (column < 0 || !is_const[column])
        return;
    for (size_t i = 0; i < id_count; i++){
        if (is_const[i] && values[i] == values[column] && signbit(values[i]) == signbit(values[column])){
            *field = ids[i];
            return;
        }
    }
}
static IrOptStatus propagate_pass(IrFunction *function){
    int *ids = NULL;
    size_t id_count = 0;
    IrOptStatus status = collect_temp_ids(function, &ids, &id_count);
    if (status != IR_OPT_OK)
        return status;
    if (!id_count){
        free(ids);
        return IR_OPT_OK;
    }
    unsigned char *is_const = calloc(id_count, sizeof(*is_const));
    double *values = calloc(id_count, sizeof(*values));
    if (!is_const || !values){
        free(is_const);
        free(values);
        free(ids);
        return IR_OPT_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->instruction_count; i++){
        IrInstruction *instruction = &function->instructions[i];
        if (is_block_start_opt(function, i))
            memset(is_const, 0, id_count * sizeof(*is_const));
        switch (instruction->op){
        case IR_MOV:
        case IR_STORE:
        case IR_DECLARE:
        case IR_UNARY:
        case IR_BRANCH:
        case IR_RETURN:
            replace_const_use(&instruction->source1, ids, id_count, is_const, values);
            break;
        case IR_BINARY:
            replace_const_use(&instruction->source1, ids, id_count, is_const, values);
            replace_const_use(&instruction->source2, ids, id_count, is_const, values);
            break;
        case IR_CALL:
            for (size_t a = 0; a < instruction->argument_count; a++)
                replace_const_use(&instruction->arguments[a], ids, id_count, is_const, values);
            break;
        case IR_INDIRECT_CALL:
            replace_const_use(&instruction->source1, ids, id_count, is_const, values);
            for (size_t a = 0; a < instruction->argument_count; a++)
                replace_const_use(&instruction->arguments[a], ids, id_count, is_const, values);
            break;
        default:
            break;
        }
        int definition = instruction_definition_opt(instruction);
        int def_column = definition >= 0 ? temp_column_opt(ids, id_count, definition) : -1;
        if (instruction->op == IR_CONST && !instruction->is_int && !instruction->is_bool){
            if (def_column >= 0){
                is_const[def_column] = 1;
                values[def_column] = instruction->constant_value;
            }
        } else if (instruction->op == IR_MOV && !instruction->is_int && !instruction->is_bool){
            int source_column = temp_column_opt(ids, id_count, instruction->source1);
            if (def_column >= 0){
                if (source_column >= 0 && is_const[source_column]){
                    is_const[def_column] = 1;
                    values[def_column] = values[source_column];
                } else {
                    is_const[def_column] = 0;
                }
            }
        } else if (def_column >= 0){
            is_const[def_column] = 0;
        }
    }
    free(values);
    free(is_const);
    free(ids);
    return IR_OPT_OK;
}
static void replace_copy_use(int *field, const int *ids, size_t id_count, const int *copy_source, const unsigned char *copy_valid){
    int column = temp_column_opt(ids, id_count, *field);
    if (column >= 0 && copy_valid[column] && copy_source[column] >= 0)
        *field = ids[copy_source[column]];
}
static IrOptStatus copy_pass(IrFunction *function){
    int *ids = NULL;
    size_t id_count = 0;
    IrOptStatus status = collect_temp_ids(function, &ids, &id_count);
    if (status != IR_OPT_OK)
        return status;
    if (!id_count){
        free(ids);
        return IR_OPT_OK;
    }
    int *copy_source = malloc(id_count * sizeof(*copy_source));
    unsigned char *copy_valid = calloc(id_count, sizeof(*copy_valid));
    if (!copy_source || !copy_valid){
        free(copy_source);
        free(copy_valid);
        free(ids);
        return IR_OPT_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->instruction_count; i++){
        IrInstruction *instruction = &function->instructions[i];
        if (is_block_start_opt(function, i))
            memset(copy_valid, 0, id_count * sizeof(*copy_valid));
        switch (instruction->op){
        case IR_MOV:
        case IR_STORE:
        case IR_DECLARE:
        case IR_UNARY:
        case IR_BRANCH:
        case IR_RETURN:
            replace_copy_use(&instruction->source1, ids, id_count, copy_source, copy_valid);
            break;
        case IR_BINARY:
            replace_copy_use(&instruction->source1, ids, id_count, copy_source, copy_valid);
            replace_copy_use(&instruction->source2, ids, id_count, copy_source, copy_valid);
            break;
        case IR_CALL:
            for (size_t a = 0; a < instruction->argument_count; a++)
                replace_copy_use(&instruction->arguments[a], ids, id_count, copy_source, copy_valid);
            break;
        case IR_INDIRECT_CALL:
            replace_copy_use(&instruction->source1, ids, id_count, copy_source, copy_valid);
            for (size_t a = 0; a < instruction->argument_count; a++)
                replace_copy_use(&instruction->arguments[a], ids, id_count, copy_source, copy_valid);
            break;
        default:
            break;
        }
        int definition = instruction_definition_opt(instruction);
        int def_column = definition >= 0 ? temp_column_opt(ids, id_count, definition) : -1;
        if (def_column >= 0){
            for (size_t k = 0; k < id_count; k++){
                if (copy_valid[k] && (k == (size_t)def_column || copy_source[k] == def_column))
                    copy_valid[k] = 0;
            }
            if (instruction->op == IR_MOV){
                int source_column = temp_column_opt(ids, id_count, instruction->source1);
                if (source_column >= 0 && source_column != def_column){
                    copy_source[def_column] = source_column;
                    copy_valid[def_column] = 1;
                }
            }
        }
    }
    free(copy_valid);
    free(copy_source);
    free(ids);
    return IR_OPT_OK;
}
static void turn_into_mov(IrInstruction *instruction, int source){
    int destination = instruction->destination;
    clear_instruction_opt(instruction);
    instruction->op = IR_MOV;
    instruction->destination = destination;
    instruction->source1 = source;
}
static IrOptStatus algebraic_pass(IrFunction *function){
    int *ids = NULL;
    size_t id_count = 0;
    IrOptStatus status = collect_temp_ids(function, &ids, &id_count);
    if (status != IR_OPT_OK)
        return status;
    if (!id_count){
        free(ids);
        return IR_OPT_OK;
    }
    unsigned char *is_const = calloc(id_count, sizeof(*is_const));
    double *values = calloc(id_count, sizeof(*values));
    if (!is_const || !values){
        free(is_const);
        free(values);
        free(ids);
        return IR_OPT_OUT_OF_MEMORY;
    }
    for (size_t i = 0; i < function->instruction_count; i++){
        IrInstruction *instruction = &function->instructions[i];
        if (is_block_start_opt(function, i))
            memset(is_const, 0, id_count * sizeof(*is_const));
        int definition = instruction_definition_opt(instruction);
        int def_column = definition >= 0 ? temp_column_opt(ids, id_count, definition) : -1;
        if (instruction->op == IR_BINARY && !instruction->is_int && !instruction->is_bool){
            int left_column = temp_column_opt(ids, id_count, instruction->source1);
            int right_column = temp_column_opt(ids, id_count, instruction->source2);
            int left_const = left_column >= 0 && is_const[left_column];
            int right_const = right_column >= 0 && is_const[right_column];
            BinaryOp op = instruction->binary_op;
            if (op == BINARY_SUB && right_const && values[right_column] == 0.0 && !signbit(values[right_column])){
                int source = instruction->source1;
                turn_into_mov(instruction, source);
            } else if (op == BINARY_MUL && right_const && values[right_column] == 1.0){
                int source = instruction->source1;
                turn_into_mov(instruction, source);
            } else if (op == BINARY_MUL && left_const && values[left_column] == 1.0){
                int source = instruction->source2;
                turn_into_mov(instruction, source);
            } else if (op == BINARY_DIV && right_const && values[right_column] == 1.0){
                int source = instruction->source1;
                turn_into_mov(instruction, source);
            }
        }
        if (instruction->op == IR_CONST && !instruction->is_int && !instruction->is_bool){
            if (def_column >= 0){
                is_const[def_column] = 1;
                values[def_column] = instruction->constant_value;
            }
        } else if (instruction->op == IR_MOV && !instruction->is_int && !instruction->is_bool){
            int source_column = temp_column_opt(ids, id_count, instruction->source1);
            if (def_column >= 0){
                if (source_column >= 0 && is_const[source_column]){
                    is_const[def_column] = 1;
                    values[def_column] = values[source_column];
                } else {
                    is_const[def_column] = 0;
                }
            }
        } else if (def_column >= 0){
            is_const[def_column] = 0;
        }
    }
    free(values);
    free(is_const);
    free(ids);
    return IR_OPT_OK;
}
typedef struct {
    int label;
    size_t index;
} OptLabel;
static int compare_opt_labels(const void *a, const void *b){
    const OptLabel *left = a;
    const OptLabel *right = b;
    return (left->label > right->label) - (left->label < right->label);
}
static IrOptStatus unreachable_pass(IrFunction *function){
    size_t count = function->instruction_count;
    if (!count)
        return IR_OPT_OK;
    OptLabel *labels = NULL;
    size_t label_count = 0;
    for (size_t i = 0; i < count; i++){
        if (function->instructions[i].op == IR_LABEL)
            label_count++;
    }
    if (label_count){
        if (label_count > SIZE_MAX / sizeof(*labels))
            return IR_OPT_OUT_OF_MEMORY;
        labels = malloc(label_count * sizeof(*labels));
        if (!labels)
            return IR_OPT_OUT_OF_MEMORY;
        size_t next = 0;
        for (size_t i = 0; i < count; i++){
            if (function->instructions[i].op == IR_LABEL){
                labels[next].label = function->instructions[i].label;
                labels[next].index = i;
                next++;
            }
        }
        if (label_count > 1)
            qsort(labels, label_count, sizeof(*labels), compare_opt_labels);
    }
    unsigned char *reachable = calloc(count, sizeof(*reachable));
    size_t *stack = malloc(count * sizeof(*stack));
    if (!reachable || !stack){
        free(reachable);
        free(stack);
        free(labels);
        return IR_OPT_OUT_OF_MEMORY;
    }
    size_t depth = 0;
    stack[depth++] = 0;
    reachable[0] = 1;
    while (depth){
        size_t index = stack[--depth];
        const IrInstruction *instruction = &function->instructions[index];
        size_t successors[2];
        size_t successor_count = 0;
        if (instruction->op == IR_RETURN){
            successor_count = 0;
        } else if (instruction->op == IR_JUMP || instruction->op == IR_BRANCH){
            OptLabel key;
            key.label = instruction->label;
            key.index = 0;
            const OptLabel *found = label_count ? bsearch(&key, labels, label_count, sizeof(*labels), compare_opt_labels) : NULL;
            if (found)
                successors[successor_count++] = found->index;
            if (instruction->op == IR_BRANCH && index + 1 < count)
                successors[successor_count++] = index + 1;
        } else if (index + 1 < count){
            successors[successor_count++] = index + 1;
        }
        for (size_t s = 0; s < successor_count; s++){
            if (!reachable[successors[s]]){
                reachable[successors[s]] = 1;
                stack[depth++] = successors[s];
            }
        }
    }
    free(labels);
    free(stack);
    size_t kept = 0;
    for (size_t i = 0; i < count; i++){
        if (reachable[i]){
            function->instructions[kept++] = function->instructions[i];
        } else {
            free(function->instructions[i].name);
            free(function->instructions[i].arguments);
        }
    }
    free(reachable);
    function->instruction_count = kept;
    return IR_OPT_OK;
}
static int instruction_uses_temp(const IrInstruction *instruction, int id){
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
        return instruction->source1 == id;
    case IR_STORE_MEM:
        return instruction->source1 == id || instruction->source2 == id;
    case IR_BINARY:
        return instruction->source1 == id || instruction->source2 == id;
    case IR_INDIRECT_CALL:
        if (instruction->source1 == id)
            return 1;
        for (size_t i = 0; i < instruction->argument_count; i++){
            if (instruction->arguments[i] == id)
                return 1;
        }
        return 0;
    case IR_CALL:
        for (size_t i = 0; i < instruction->argument_count; i++){
            if (instruction->arguments[i] == id)
                return 1;
        }
        return 0;
    default:
        return 0;
    }
}
static int is_removable_dead(const IrInstruction *instruction){
    if (instruction->destination == 0)
        return 0;
    switch (instruction->op){
    case IR_CONST:
    case IR_MOV:
    case IR_UNARY:
        return 1;
    case IR_BINARY:
        return instruction->binary_op == BINARY_EQ || instruction->binary_op == BINARY_NE ||
               instruction->binary_op == BINARY_LT || instruction->binary_op == BINARY_LE ||
               instruction->binary_op == BINARY_GT || instruction->binary_op == BINARY_GE ||
               instruction->binary_op == BINARY_AND || instruction->binary_op == BINARY_OR;
    default:
        return 0;
    }
}
static IrOptStatus dead_pass(IrFunction *function){
    int removed_any = 1;
    while (removed_any){
        removed_any = 0;
        size_t count = function->instruction_count;
        if (!count)
            return IR_OPT_OK;
        int *ids = NULL;
        size_t id_count = 0;
        IrOptStatus status = collect_temp_ids(function, &ids, &id_count);
        if (status != IR_OPT_OK)
            return status;
        if (!id_count){
            free(ids);
            return IR_OPT_OK;
        }
        OptLabel *labels = NULL;
        size_t label_count = 0;
        for (size_t i = 0; i < count; i++){
            if (function->instructions[i].op == IR_LABEL)
                label_count++;
        }
        if (label_count){
            labels = malloc(label_count * sizeof(*labels));
            if (!labels){
                free(ids);
                return IR_OPT_OUT_OF_MEMORY;
            }
            size_t next = 0;
            for (size_t i = 0; i < count; i++){
                if (function->instructions[i].op == IR_LABEL){
                    labels[next].label = function->instructions[i].label;
                    labels[next].index = i;
                    next++;
                }
            }
            if (label_count > 1)
                qsort(labels, label_count, sizeof(*labels), compare_opt_labels);
        }
        size_t words = (id_count + 63) / 64;
        if (count > SIZE_MAX / (words * sizeof(unsigned long long))){
            free(labels);
            free(ids);
            return IR_OPT_OUT_OF_MEMORY;
        }
        unsigned long long *live_in = calloc(count * words, sizeof(*live_in));
        unsigned long long *live_out = calloc(count * words, sizeof(*live_out));
        if (!live_in || !live_out){
            free(live_in);
            free(live_out);
            free(labels);
            free(ids);
            return IR_OPT_OUT_OF_MEMORY;
        }
        int changed = 1;
        while (changed){
            changed = 0;
            for (size_t rev = count; rev > 0; rev--){
                size_t i = rev - 1;
                const IrInstruction *instruction = &function->instructions[i];
                unsigned long long *out_bits = &live_out[i * words];
                memset(out_bits, 0, words * sizeof(*out_bits));
                size_t successors[2];
                size_t successor_count = 0;
                if (instruction->op == IR_JUMP || instruction->op == IR_BRANCH){
                    OptLabel key;
                    key.label = instruction->label;
                    key.index = 0;
                    const OptLabel *found = label_count ? bsearch(&key, labels, label_count, sizeof(*labels), compare_opt_labels) : NULL;
                    if (found)
                        successors[successor_count++] = found->index;
                    if (instruction->op == IR_BRANCH && i + 1 < count)
                        successors[successor_count++] = i + 1;
                } else if (instruction->op != IR_RETURN && i + 1 < count){
                    successors[successor_count++] = i + 1;
                }
                for (size_t s = 0; s < successor_count; s++){
                    for (size_t w = 0; w < words; w++)
                        out_bits[w] |= live_in[successors[s] * words + w];
                }
                unsigned long long *in_bits = &live_in[i * words];
                for (size_t w = 0; w < words; w++){
                    unsigned long long before = in_bits[w];
                    in_bits[w] = out_bits[w];
                    int definition = instruction_definition_opt(instruction);
                    if (definition >= 0){
                        int column = temp_column_opt(ids, id_count, definition);
                        if (column >= 0 && (int)(column / 64) == (int)w)
                            in_bits[w] &= ~(1ULL << (column % 64));
                    }
                    for (size_t c = 0; c < id_count; c++){
                        if (instruction_uses_temp(instruction, ids[c]) && (int)(c / 64) == (int)w)
                            in_bits[w] |= 1ULL << (c % 64);
                    }
                    if (in_bits[w] != before)
                        changed = 1;
                }
            }
        }
        size_t kept = 0;
        for (size_t i = 0; i < count; i++){
            IrInstruction *instruction = &function->instructions[i];
            int definition = instruction_definition_opt(instruction);
            int column = definition >= 0 ? temp_column_opt(ids, id_count, definition) : -1;
            int live = column >= 0 && ((live_out[i * words + column / 64] >> (column % 64)) & 1ULL);
            if (is_removable_dead(instruction) && column >= 0 && !live){
                free(instruction->name);
                free(instruction->arguments);
                removed_any = 1;
            } else {
                function->instructions[kept++] = *instruction;
            }
        }
        function->instruction_count = kept;
        free(live_out);
        free(live_in);
        free(labels);
        free(ids);
        if (kept == count)
            break;
    }
    return IR_OPT_OK;
}
static IrOptStatus optimize_function_inplace(IrFunction *function, const IrOptOptions *options){
    if (options->unreachable_code){
        IrOptStatus status = unreachable_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
    if (options->constant_folding){
        IrOptStatus status = fold_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
    if (options->constant_propagation){
        IrOptStatus status = propagate_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
    if (options->copy_propagation){
        IrOptStatus status = copy_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
    if (options->algebraic){
        IrOptStatus status = algebraic_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
    if (options->dead_code){
        IrOptStatus status = dead_pass(function);
        if (status != IR_OPT_OK)
            return status;
    }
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
    /* A standalone function may reference its lexical parent/captures,
     * which a one-function wrapper module cannot validate; the module
     * API performs full validation. */
    IrOptOptions defaults = ir_opt_default_options();
    const IrOptOptions *active = options ? options : &defaults;
    IrOptStatus status = optimize_function_inplace(copy, active);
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
