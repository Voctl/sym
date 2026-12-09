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
#include "ir_lower.h"
typedef struct {
    IrModule *module;
    size_t function_index;
    int next_temp;
    int next_label;
    int result_temp;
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
static void finish_function(Lowerer *ctx);
static int lower_number_value(const Expr *expr, double *value){
    char *end = NULL;
    errno = 0;
    double number = strtod(expr->as.number.lexeme, &end);
    if (end == expr->as.number.lexeme || *end != '\0' || errno == ERANGE || !isfinite(number))
        return 0;
    *value = number;
    return 1;
}
static void emit_label(Lowerer *ctx, int label){
    IrInstruction *instruction = make_instruction(IR_LABEL);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->label = label;
    emit(ctx, instruction);
}
static void emit_jump(Lowerer *ctx, int label){
    IrInstruction *instruction = make_instruction(IR_JUMP);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->label = label;
    emit(ctx, instruction);
}
static void emit_branch(Lowerer *ctx, int source, int label){
    IrInstruction *instruction = make_instruction(IR_BRANCH);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->source1 = source;
    instruction->label = label;
    emit(ctx, instruction);
}
static void emit_const(Lowerer *ctx, int destination, double value){
    IrInstruction *instruction = make_instruction(IR_CONST);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->destination = destination;
    instruction->constant_value = value;
    emit(ctx, instruction);
}
static void lower_logical_expr(Lowerer *ctx, const Expr *expr, int *result){
    BinaryOp op = expr->as.binary.op;
    int left = -1;
    lower_expr(ctx, expr->as.binary.left, &left);
    if (ctx->status != IR_LOWER_OK)
        return;
    int destination = new_temp(ctx);
    if (destination < 0)
        return;
    int label_rhs = new_label(ctx);
    int label_short = new_label(ctx);
    int label_end = new_label(ctx);
    if (label_rhs < 0 || label_short < 0 || label_end < 0)
        return;
    if (op == BINARY_AND){
        emit_branch(ctx, left, label_rhs);
        emit_jump(ctx, label_short);
        emit_label(ctx, label_rhs);
        int right = -1;
        lower_expr(ctx, expr->as.binary.right, &right);
        if (ctx->status != IR_LOWER_OK)
            return;
        IrInstruction *instruction = make_instruction(IR_BINARY);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->destination = destination;
        instruction->source1 = left;
        instruction->source2 = right;
        instruction->binary_op = op;
        emit(ctx, instruction);
        emit_jump(ctx, label_end);
        emit_label(ctx, label_short);
        emit_const(ctx, destination, 0.0);
        emit_label(ctx, label_end);
    } else {
        emit_branch(ctx, left, label_short);
        emit_label(ctx, label_rhs);
        int right = -1;
        lower_expr(ctx, expr->as.binary.right, &right);
        if (ctx->status != IR_LOWER_OK)
            return;
        IrInstruction *instruction = make_instruction(IR_BINARY);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->destination = destination;
        instruction->source1 = left;
        instruction->source2 = right;
        instruction->binary_op = op;
        emit(ctx, instruction);
        emit_jump(ctx, label_end);
        emit_label(ctx, label_short);
        emit_const(ctx, destination, 1.0);
        emit_label(ctx, label_end);
    }
    if (ctx->status == IR_LOWER_OK)
        *result = destination;
}
static void init_result_temp(Lowerer *ctx){
    ctx->result_temp = new_temp(ctx);
    if (ctx->result_temp < 0)
        return;
    emit_const(ctx, ctx->result_temp, 0.0);
}
static void emit_mov(Lowerer *ctx, int destination, int source){
    IrInstruction *instruction = make_instruction(IR_MOV);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->destination = destination;
    instruction->source1 = source;
    emit(ctx, instruction);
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
        if (expr->as.binary.op == BINARY_AND || expr->as.binary.op == BINARY_OR)
            lower_logical_expr(ctx, expr, result);
        else
            lower_binary_expr(ctx, expr, result);
        return;
    case EXPR_CALL:
        lower_call_expr(ctx, expr, result);
        return;
    }
    ctx->status = IR_LOWER_UNSUPPORTED;
}
static void emit_store(Lowerer *ctx, const char *name, int source){
    if (!name || !name[0]){
        ctx->status = IR_LOWER_INVALID_AST;
        return;
    }
    IrInstruction *instruction = make_instruction(IR_STORE);
    if (!instruction){
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    instruction->source1 = source;
    instruction->name = copy_string(name);
    if (!instruction->name){
        instruction_free(instruction);
        ctx->status = IR_LOWER_OUT_OF_MEMORY;
        return;
    }
    emit(ctx, instruction);
}
static void lower_stmt(Lowerer *ctx, const Stmt *stmt){
    if (ctx->status != IR_LOWER_OK)
        return;
    if (!stmt){
        ctx->status = IR_LOWER_INVALID_AST;
        return;
    }
    switch (stmt->kind){
    case STMT_EXPRESSION: {
        int value = -1;
        lower_expr(ctx, stmt->as.expression, &value);
        if (ctx->status == IR_LOWER_OK){
            emit_mov(ctx, ctx->result_temp, value);
            ctx->last_temp = value;
            ctx->has_last = 1;
        }
        return;
    }
    case STMT_LET: {
        if (!stmt->as.let.name || !stmt->as.let.name[0]){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int value = -1;
        lower_expr(ctx, stmt->as.let.initializer, &value);
        if (ctx->status == IR_LOWER_OK)
            emit_store(ctx, stmt->as.let.name, value);
        return;
    }
    case STMT_ASSIGN: {
        if (!stmt->as.assign.name || !stmt->as.assign.name[0]){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int value = -1;
        lower_expr(ctx, stmt->as.assign.value, &value);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_store(ctx, stmt->as.assign.name, value);
        if (ctx->status == IR_LOWER_OK)
            emit_mov(ctx, ctx->result_temp, value);
        if (ctx->status == IR_LOWER_OK){
            ctx->last_temp = value;
            ctx->has_last = 1;
        }
        return;
    }
    case STMT_BLOCK: {
        if (stmt->as.block.statement_count && !stmt->as.block.statements){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        emit_const(ctx, ctx->result_temp, 0.0);
        if (ctx->status != IR_LOWER_OK)
            return;
        for (size_t i = 0; i < stmt->as.block.statement_count; i++){
            lower_stmt(ctx, stmt->as.block.statements[i]);
            if (ctx->status != IR_LOWER_OK)
                return;
        }
        return;
    }
    case STMT_RETURN: {
        int value = -1;
        if (stmt->as.return_statement.value){
            lower_expr(ctx, stmt->as.return_statement.value, &value);
            if (ctx->status != IR_LOWER_OK)
                return;
        } else {
            value = new_temp(ctx);
            if (value < 0)
                return;
            IrInstruction *constant = make_instruction(IR_CONST);
            if (!constant){
                ctx->status = IR_LOWER_OUT_OF_MEMORY;
                return;
            }
            constant->destination = value;
            emit(ctx, constant);
            if (ctx->status != IR_LOWER_OK)
                return;
        }
        IrInstruction *instruction = make_instruction(IR_RETURN);
        if (!instruction){
            ctx->status = IR_LOWER_OUT_OF_MEMORY;
            return;
        }
        instruction->source1 = value;
        emit(ctx, instruction);
        return;
    }
    case STMT_IF: {
        if (!stmt->as.if_statement.then_branch){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int condition = -1;
        lower_expr(ctx, stmt->as.if_statement.condition, &condition);
        if (ctx->status != IR_LOWER_OK)
            return;
        int label_then = new_label(ctx);
        int label_else = new_label(ctx);
        int label_end = new_label(ctx);
        if (label_then < 0 || label_else < 0 || label_end < 0)
            return;
        emit_branch(ctx, condition, label_then);
        emit_jump(ctx, label_else);
        emit_label(ctx, label_then);
        lower_stmt(ctx, stmt->as.if_statement.then_branch);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_jump(ctx, label_end);
        emit_label(ctx, label_else);
        if (stmt->as.if_statement.else_branch)
            lower_stmt(ctx, stmt->as.if_statement.else_branch);
        else
            emit_const(ctx, ctx->result_temp, 0.0);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_label(ctx, label_end);
        return;
    }
    case STMT_WHILE: {
        if (!stmt->as.while_statement.body){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        int label_condition = new_label(ctx);
        int label_body = new_label(ctx);
        int label_exit = new_label(ctx);
        if (label_condition < 0 || label_body < 0 || label_exit < 0)
            return;
        emit_const(ctx, ctx->result_temp, 0.0);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_label(ctx, label_condition);
        int condition = -1;
        lower_expr(ctx, stmt->as.while_statement.condition, &condition);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_branch(ctx, condition, label_body);
        emit_jump(ctx, label_exit);
        emit_label(ctx, label_body);
        lower_stmt(ctx, stmt->as.while_statement.body);
        if (ctx->status != IR_LOWER_OK)
            return;
        emit_jump(ctx, label_condition);
        emit_label(ctx, label_exit);
        return;
    }
    case STMT_FUNCTION: {
        if (!stmt->as.function.body || !stmt->as.function.name || !stmt->as.function.name[0]){
            ctx->status = IR_LOWER_INVALID_AST;
            return;
        }
        size_t index = 0;
        IrLowerStatus status = add_function(ctx->module, stmt->as.function.name,
            stmt->as.function.parameters, stmt->as.function.parameter_count, &index);
        if (status != IR_LOWER_OK){
            ctx->status = status;
            return;
        }
        Lowerer child;
        memset(&child, 0, sizeof(child));
        child.module = ctx->module;
        child.function_index = index;
        child.last_temp = -1;
        child.result_temp = -1;
        init_result_temp(&child);
        lower_stmt(&child, stmt->as.function.body);
        finish_function(&child);
        if (child.status != IR_LOWER_OK)
            ctx->status = child.status;
        return;
    }
    default:
        ctx->status = IR_LOWER_UNSUPPORTED;
        return;
    }
}
static void finish_function(Lowerer *ctx){
    if (ctx->status != IR_LOWER_OK)
        return;
    int returned = ctx->result_temp;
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
    ctx.result_temp = -1;
    init_result_temp(&ctx);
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
