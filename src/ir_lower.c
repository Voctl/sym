/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ir_lower.h"
typedef struct {
    IrModule *module;
    size_t function_index;
    int next_temp;
    int next_label;
    int last_temp;
    int has_last;
    IrLowerStatus status;
} Lowerer;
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
static IrFunction *current_function(const Lowerer *ctx){
    return &ctx->module->functions[ctx->function_index];
}
static int new_temp(Lowerer *ctx){
    if (ctx->status != IR_LOWER_OK)
        return -1;
    if (ctx->next_temp == INT_MAX){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return -1;
    }
    return ctx->next_temp++;
}
static int new_label(Lowerer *ctx){
    if (ctx->status != IR_LOWER_OK)
        return -1;
    if (ctx->next_label == INT_MAX){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return -1;
    }
    return ctx->next_label++;
}
static void instruction_free(IrInstruction *instruction){
    if (!instruction)
        return;
    free(instruction->name);
    free(instruction->arguments);
    free(instruction);
}
static IrInstruction *make_instruction(IrOp op){
    IrInstruction *instruction = calloc(1, sizeof(*instruction));
    if (!instruction)
        return NULL;
    instruction->op = op;
    instruction->destination = -1;
    instruction->source1 = -1;
    instruction->source2 = -1;
    instruction->label = -1;
    return instruction;
}
static void emit(Lowerer *ctx, IrInstruction *instruction){
    if (!instruction){
        if (ctx->status == IR_LOWER_OK)
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    if (ctx->status != IR_LOWER_OK){
        instruction_free(instruction);
        return;
    }
    IrFunction *function = current_function(ctx);
    if (function->instruction_count == SIZE_MAX){
        instruction_free(instruction);
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    IrInstruction *items = realloc(function->instructions, (function->instruction_count + 1) * sizeof(*items));
    if (!items){
        instruction_free(instruction);
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    function->instructions = items;
    items[function->instruction_count++] = *instruction;
    free(instruction);
}
static IrLowerStatus add_function(IrModule *module, const char *name, char *const *parameters, size_t parameter_count, size_t *index){
    if (!name || !name[0] || (parameter_count && !parameters))
        return IR_LOWER_INVALID_AST;
    if (module->function_count == SIZE_MAX)
        return IR_LOWER_OUT_OF_MEMORY;
    IrFunction *items = realloc(module->functions, (module->function_count + 1) * sizeof(*items));
    if (!items)
        return IR_LOWER_OUT_OF_MEMORY;
    module->functions = items;
    IrFunction *function = &items[module->function_count];
    memset(function, 0, sizeof(*function));
    function->name = copy_string(name);
    if (!function->name)
        return IR_LOWER_OUT_OF_MEMORY;
    if (parameter_count){
        function->parameters = calloc(parameter_count, sizeof(*function->parameters));
        if (!function->parameters){
            free(function->name);
            function->name = NULL;
            return IR_LOWER_OUT_OF_MEMORY;
        }
        function->parameter_count = parameter_count;
        for (size_t i = 0; i < parameter_count; i++){
            function->parameters[i] = copy_string(parameters[i]);
            if (!function->parameters[i]){
                for (size_t j = 0; j < i; j++)
                    free(function->parameters[j]);
                free(function->parameters);
                free(function->name);
                memset(function, 0, sizeof(*function));
                return IR_LOWER_OUT_OF_MEMORY;
            }
        }
    }
    *index = module->function_count;
    module->function_count++;
    return IR_LOWER_OK;
}
static void lower_expr(Lowerer *ctx, const Expr *expr, int *result);
static void lower_stmt(Lowerer *ctx, const Stmt *stmt);
static int lower_number_value(const Expr *expr, double *value){
    char *end = NULL;
    errno = 0;
    double number = strtod(expr->as.number.lexeme, &end);
    if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(number))
        return 0;
    *value = number;
    return 1;
}
static void lower_binary_expr(Lowerer *ctx, const Expr *expr, int *result){
    int left = -1;
    int right = -1;
    lower_expr(ctx, expr->as.binary.left, &left);
    if (ctx->status != IR_LOWER_OK)
        return;
    lower_expr(ctx, expr->as.binary.right, &right);
    if (ctx->status != IR_LOWER_OK)
        return;
    int destination = new_temp(ctx);
    if (destination < 0)
        return;
    IrInstruction *instruction = make_instruction(IR_BINARY);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->destination = destination;
    instruction->source1 = left;
    instruction->source2 = right;
    instruction->binary_op = expr->as.binary.op;
    emit(ctx, instruction);
    *result = destination;
}
static void lower_call_expr(Lowerer *ctx, const Expr *expr, int *result){
    if (!expr->as.call.name || !expr->as.call.name[0] || (expr->as.call.argument_count && !expr->as.call.arguments)){
        ctx->status = IR_LOWER_INVALID_AST;
        return;
    }
    size_t count = expr->as.call.argument_count;
    int *arguments = NULL;
    if (count){
        if (count > SIZE_MAX / sizeof(*arguments)){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        arguments = calloc(count, sizeof(*arguments));
        if (!arguments){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
    }
    for (size_t i = 0; i < count; i++){
        lower_expr(ctx, expr->as.call.arguments[i], &arguments[i]);
        if (ctx->status != IR_LOWER_OK){
            free(arguments);
            return;
        }
    }
    int destination = new_temp(ctx);
    if (destination < 0){
        free(arguments);
        return;
    }
    IrInstruction *instruction = make_instruction(IR_CALL);
    if (!instruction){
        free(arguments);
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->destination = destination;
    instruction->name = copy_string(expr->as.call.name);
    instruction->arguments = arguments;
    instruction->argument_count = count;
    if (!instruction->name){
        instruction_free(instruction);
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    emit(ctx, instruction);
    *result = destination;
}
static void lower_expr(Lowerer *ctx, const Expr *expr, int *result){
    *result = -1;
    if (ctx->status != IR_LOWER_OK)
        return;
    if (!expr){
        ctx->status = IR_LOWER_INVALID_AST;
        return;
    }
    switch (expr->kind){
    case EXPR_NUMBER: {
        double value = 0.0;
        if (!expr->as.number.lexeme || !lower_number_value(expr, &value)){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int destination = new_temp(ctx);
        if (destination < 0)
            return;
        IrInstruction *instruction = make_instruction(IR_CONST);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->destination = destination;
        instruction->constant_value = value;
        emit(ctx, instruction);
        *result = destination;
        return;
    }
    case EXPR_SYMBOL: {
        if (!expr->as.symbol.name || !expr->as.symbol.name[0]){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int destination = new_temp(ctx);
        if (destination < 0)
            return;
        IrInstruction *instruction = make_instruction(IR_LOAD);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->destination = destination;
        instruction->name = copy_string(expr->as.symbol.name);
        if (!instruction->name){
            instruction_free(instruction);
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        emit(ctx, instruction);
        *result = destination;
        return;
    }
    case EXPR_UNARY: {
        int operand = -1;
        lower_expr(ctx, expr->as.unary.operand, &operand);
        if (ctx->status != IR_LOWER_OK)
            return;
        if (expr->as.unary.op == UNARY_POSITIVE){
            *result = operand;
            return;
        }
        if (expr->as.unary.op != UNARY_NEGATIVE && expr->as.unary.op != UNARY_NOT){
            ctx->status = IR_LOWER_UNSUPPORTED;
            return;
        }
        int destination = new_temp(ctx);
        if (destination < 0)
            return;
        IrInstruction *instruction = make_instruction(IR_UNARY);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->destination = destination;
        instruction->source1 = operand;
        instruction->unary_op = expr->as.unary.op;
        emit(ctx, instruction);
        *result = destination;
        return;
    }
    case EXPR_BINARY:
        if (expr->as.binary.op == BINARY_AND || expr->as.binary.op == BINARY_OR){
            ctx->status = IR_LOWER_UNSUPPORTED;
            return;
        }
        lower_binary_expr(ctx, expr, result);
        return;
    case EXPR_CALL:
        lower_call_expr(ctx, expr, result);
        return;
    }
    ctx->status = IR_LOWER_UNSUPPORTED;
}
static void lower_stmt(Lowerer *ctx, const Stmt *stmt){
    (void)ctx;
    (void)stmt;
    if (ctx->status == IR_LOWER_OK)
        ctx->status = IR_LOWER_UNSUPPORTED;
}
static void finish_function(Lowerer *ctx){
    if (ctx->status != IR_LOWER_OK)
        return;
    int returned = ctx->last_temp;
    if (!ctx->has_last){
        returned = new_temp(ctx);
        if (returned < 0)
            return;
        IrInstruction *constant = make_instruction(IR_CONST);
        if (!constant){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        constant->destination = returned;
        emit(ctx, constant);
    }
    IrInstruction *instruction = make_instruction(IR_RETURN);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->source1 = returned;
    emit(ctx, instruction);
}
IrLowerStatus ir_lower_statement(const Stmt *statement, IrModule **result){
    if (result)
        *result = NULL;
    if (!statement || !result)
        return IR_LOWER_INVALID_AST;
    IrModule *module = ir_module_new();
    if (!module)
        return IR_LOWER_OUT_OF_MEMORY;
    size_t index = 0;
    IrLowerStatus status = add_function(module, "main", NULL, 0, &index);
    if (status != IR_LOWER_OK){
        ir_module_free(module);
        return status;
    }
    Lowerer ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.module = module;
    ctx.function_index = index;
    ctx.last_temp = -1;
    lower_stmt(&ctx, statement);
    finish_function(&ctx);
    if (ctx.status != IR_LOWER_OK){
        ir_module_free(module);
        return ctx.status;
    }
    *result = module;
    return IR_LOWER_OK;
}
const char *ir_lower_status_string(IrLowerStatus status){
    switch (status){
    case IR_LOWER_OK: return "ok";
    case IR_LOWER_INVALID_AST: return "invalid AST";
    case IR_LOWER_UNSUPPORTED: return "unsupported construct";
    case IR_LOWER_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid AST";
}
