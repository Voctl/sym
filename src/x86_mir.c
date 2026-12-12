/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include "x86_mir.h"
const char *x86_mnemonic_name(X86Mnemonic op){
    switch (op){
    case X86_MOV: return "mov";
    case X86_MOVSD: return "movsd";
    case X86_MOVD: return "movd";
    case X86_MOVZX: return "movzx";
    case X86_MOVSXD: return "movsxd";
    case X86_MOVSX: return "movsx";
    case X86_LEA: return "lea";
    case X86_XCHG: return "xchg";
    case X86_PUSH: return "push";
    case X86_POP: return "pop";
    case X86_ADD: return "add";
    case X86_SUB: return "sub";
    case X86_IMUL: return "imul";
    case X86_MUL: return "mul";
    case X86_SHL: return "shl";
    case X86_SHR: return "shr";
    case X86_SAR: return "sar";
    case X86_IDIV: return "idiv";
    case X86_CQO: return "cqo";
    case X86_NEG: return "neg";
    case X86_NOT: return "not";
    case X86_AND: return "and";
    case X86_OR: return "or";
    case X86_XOR: return "xor";
    case X86_CMP: return "cmp";
    case X86_TEST: return "test";
    case X86_UCOMISD: return "ucomisd";
    case X86_XORPS: return "xorps";
    case X86_XORPD: return "xorpd";
    case X86_ANDPD: return "andpd";
    case X86_ORPD: return "orpd";
    case X86_ADDSD: return "addsd";
    case X86_SUBSD: return "subsd";
    case X86_MULSD: return "mulsd";
    case X86_DIVSD: return "divsd";
    case X86_CVTTSD2SI: return "cvttsd2si";
    case X86_CVTSI2SD: return "cvtsi2sd";
    case X86_SETE: return "sete";
    case X86_SETNE: return "setne";
    case X86_SETL: return "setl";
    case X86_SETLE: return "setle";
    case X86_SETG: return "setg";
    case X86_SETGE: return "setge";
    case X86_SETB: return "setb";
    case X86_SETBE: return "setbe";
    case X86_SETA: return "seta";
    case X86_SETAE: return "setae";
    case X86_JE: return "je";
    case X86_JNE: return "jne";
    case X86_JL: return "jl";
    case X86_JLE: return "jle";
    case X86_JG: return "jg";
    case X86_JGE: return "jge";
    case X86_JB: return "jb";
    case X86_JBE: return "jbe";
    case X86_JA: return "ja";
    case X86_JAE: return "jae";
    case X86_JMP: return "jmp";
    case X86_CALL: return "call";
    case X86_RET: return "ret";
    case X86_NOP: return "nop";
    }
    return "?";
}
static void instruction_free(X86Instruction *instruction){
    for (size_t i = 0; instruction && i < instruction->operand_count && i < 3; i++)
        free(instruction->operands[i].symbol);
    free(instruction->symbol);
    if (instruction->arguments){
        for (size_t a = 0; a < instruction->argument_count; a++)
            free(instruction->arguments[a].symbol);
        free(instruction->arguments);
        free(instruction->argument_sizes);
        free(instruction->argument_classes);
    }
}
void x86_frame_free(X86StackFrame *frame){
    if (!frame)
        return;
    free(frame->slots);
    free(frame->saved_registers);
    free(frame);
}
void x86_machine_free(X86MachineModule *module){
    if (!module)
        return;
    if (module->functions){
        for (size_t f = 0; f < module->function_count; f++){
            X86MachineFunction *function = &module->functions[f];
            free(function->name);
            if (function->parameters){
                for (size_t i = 0; i < function->parameter_count; i++){
                    free(function->parameters[i].name);
                    free(function->parameters[i].location.symbol);
                }
                free(function->parameters);
            }
            free(function->captures);
            if (function->slots){
                for (size_t i = 0; i < function->slot_count; i++)
                    free(function->slots[i].name);
                free(function->slots);
            }
            if (function->blocks){
                for (size_t b = 0; b < function->block_count; b++){
                    X86BasicBlock *block = &function->blocks[b];
                    for (size_t i = 0; i < block->instruction_count; i++)
                        instruction_free(&block->instructions[i]);
                    free(block->instructions);
                    free(block->successor_ids);
                    free(block->predecessor_ids);
                }
                free(function->blocks);
            }
            x86_frame_free(function->frame);
        }
        free(module->functions);
    }
    for (size_t i = 0; i < module->string_count; i++)
        free(module->strings[i]);
    free(module->strings);
    free(module->string_lengths);
    free(module);
}
static void print_operand(FILE *stream, const X86Operand *operand){
    switch (operand->kind){
    case X86_OPERAND_REGISTER:
        fprintf(stream, "%s", x86_register_name(operand->reg, operand->width_bits));
        break;
    case X86_OPERAND_IMMEDIATE:
        if (operand->value_kind == MIR_VALUE_FLOAT && operand->width_bits == 128)
            fprintf(stream, "%.17g", operand->float_value);
        else
            fprintf(stream, "%lld", (long long)operand->immediate);
        break;
    case X86_OPERAND_MEMORY:
        if (operand->symbol)
            fprintf(stream, "%s%+lld", operand->symbol, (long long)operand->displacement);
        else if (operand->slot_kind != X86_SLOT_NONE)
            fprintf(stream, "[%s%+lld]", x86_register_name(operand->base, 64), (long long)operand->displacement);
        else
            fprintf(stream, "[%s%+lld]", x86_register_name(operand->base, 64), (long long)operand->displacement);
        break;
    case X86_OPERAND_LABEL:
        fprintf(stream, "b%d", operand->label_id);
        break;
    }
}
static void print_instruction(FILE *stream, const X86Instruction *instruction){
    fprintf(stream, "    %s", x86_mnemonic_name(instruction->op));
    if (instruction->op == X86_CALL){
        fprintf(stream, " %s#%d(", instruction->symbol ? instruction->symbol : "?", instruction->function_id);
        for (size_t i = 0; i < instruction->argument_count; i++){
            if (i)
                fputs(", ", stream);
            print_operand(stream, &instruction->arguments[i]);
        }
        fputc(')', stream);
        if (instruction->operand_count)
            fprintf(stream, " -> %%%d", (int)instruction->operands[0].reg);
        fputc('\n', stream);
        return;
    }
    for (size_t i = 0; i < instruction->operand_count && i < 3; i++){
        fputs(i ? ", " : " ", stream);
        print_operand(stream, &instruction->operands[i]);
    }
    fputc('\n', stream);
}
void x86_machine_print(FILE *stream, const X86MachineModule *module){
    if (!stream || !module)
        return;
    for (size_t f = 0; f < module->function_count; f++){
        const X86MachineFunction *function = &module->functions[f];
        fprintf(stream, "function %s#%d:\n", function->name ? function->name : "?", function->id);
        for (size_t b = 0; b < function->block_count; b++){
            fprintf(stream, "block b%zu:\n", b);
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++)
                print_instruction(stream, &function->blocks[b].instructions[i]);
        }
    }
}
static int reg_class_ok(X86Reg reg, X86RegisterClass reg_class){
    const X86RegisterInfo *info = x86_register_info(reg);
    return info && info->reg_class == reg_class;
}
static X86MachineStatus validate_operand(const X86MachineModule *module, const X86MachineFunction *function, const MirRegisterPool *pool, const X86Operand *operand, int is_destination){
    (void)0;
    (void)module;
    (void)function;
    switch (operand->kind){
    case X86_OPERAND_REGISTER: {
        const X86RegisterInfo *info = x86_register_info(operand->reg);
        if (!info)
            return X86_MACHINE_INVALID_REGISTER;
        if (info->reg_class == X86_CLASS_GP){
            if (operand->width_bits != 8 && operand->width_bits != 16 && operand->width_bits != 32 && operand->width_bits != 64)
                return X86_MACHINE_INVALID_OPERAND;
        } else if (operand->width_bits != 128) {
            return X86_MACHINE_INVALID_OPERAND;
        }
        if (operand->virtual_register >= 0 && pool){
            int found = 0;
            for (size_t i = 0; i < pool->register_count; i++){
                if (pool->registers[i].id == (int)operand->reg)
                    found = 1;
            }
            if (!found && operand->reg != X86_RAX && operand->reg != X86_XMM0 &&
                operand->reg != X86_R11 && operand->reg != X86_XMM15)
                return X86_MACHINE_INVALID_REGISTER;
        }
        if (is_destination && operand->virtual_register >= 0 && info->reserved)
            return X86_MACHINE_INVALID_REGISTER;
        return X86_MACHINE_OK;
    }
    case X86_OPERAND_IMMEDIATE:
        if (is_destination)
            return X86_MACHINE_INVALID_OPERAND;
        return X86_MACHINE_OK;
    case X86_OPERAND_MEMORY:
        if (!reg_class_ok(operand->base, X86_CLASS_GP))
            return X86_MACHINE_INVALID_OPERAND;
        if (operand->index != (X86Reg)-1 && !reg_class_ok(operand->index, X86_CLASS_GP))
            return X86_MACHINE_INVALID_OPERAND;
        if (operand->index == X86_RSP)
            return X86_MACHINE_INVALID_OPERAND;
        if (operand->scale != 1 && operand->scale != 2 && operand->scale != 4 && operand->scale != 8)
            return X86_MACHINE_INVALID_OPERAND;
        if (operand->slot_kind != X86_SLOT_NONE && operand->slot_id < 0)
            return X86_MACHINE_INVALID_OPERAND;
        return X86_MACHINE_OK;
    case X86_OPERAND_LABEL:
        if (operand->label_id < 0 || (size_t)operand->label_id >= function->block_count)
            return X86_MACHINE_INVALID_LABEL;
        return X86_MACHINE_OK;
    }
    return X86_MACHINE_INVALID_OPERAND;
}
static int is_terminator(X86Mnemonic op){
    return op == X86_JMP || op == X86_RET || (op >= X86_JE && op <= X86_JAE);
}
static X86MachineStatus validate_instruction(const X86MachineModule *module, const X86MachineFunction *function, const MirRegisterPool *pool, const X86Instruction *instruction){
    if (instruction->op < 0 || instruction->op > X86_NOP)
        return X86_MACHINE_INVALID_INSTRUCTION;
    if (instruction->operand_count > 3)
        return X86_MACHINE_INVALID_INSTRUCTION;
    for (size_t i = 0; i < instruction->implicit_count; i++){
        if (!x86_register_is_valid(instruction->implicit_registers[i]))
            return X86_MACHINE_INVALID_REGISTER;
    }
    if (instruction->op == X86_CALL){
        if (!instruction->symbol || !instruction->symbol[0])
            return X86_MACHINE_INVALID_CALL;
        if (instruction->function_id >= 0){
            int found = 0;
            for (size_t f = 0; f < module->function_count; f++){
                if (module->functions[f].id == instruction->function_id){
                    found = 1;
                    if (instruction->argument_count != module->functions[f].parameter_count)
                        return X86_MACHINE_INVALID_CALL;
                }
            }
            if (!found)
                return X86_MACHINE_INVALID_CALL;
        }
        for (size_t a = 0; a < instruction->argument_count; a++){
            X86MachineStatus status = validate_operand(module, function, pool, &instruction->arguments[a], 0);
            if (status != X86_MACHINE_OK)
                return status;
        }
        if (instruction->operand_count > 1){
            X86MachineStatus status = validate_operand(module, function, pool, &instruction->operands[1], 0);
            if (status != X86_MACHINE_OK)
                return status;
        }
        if (instruction->operand_count && instruction->operands[0].kind == X86_OPERAND_REGISTER){
            return validate_operand(module, function, pool, &instruction->operands[0], 1);
        }
        return X86_MACHINE_OK;
    }
    for (size_t i = 0; i < instruction->operand_count; i++){
        X86MachineStatus status = validate_operand(module, function, pool, &instruction->operands[i], i == 0);
        if (status != X86_MACHINE_OK)
            return status;
    }
    switch (instruction->op){
    case X86_RET:
        return instruction->operand_count == 0 ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    case X86_NOP:
    case X86_CQO:
        return instruction->operand_count == 0 ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    case X86_JMP:
        return instruction->operand_count == 1 && instruction->operands[0].kind == X86_OPERAND_LABEL ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    case X86_MOV:
    case X86_MOVSD:
    case X86_MOVD:
    case X86_MOVZX:
    case X86_MOVSXD:
    case X86_MOVSX:
    case X86_LEA:
    case X86_ADD:
    case X86_SUB:
    case X86_IMUL:
    case X86_AND:
    case X86_OR:
    case X86_ADDSD:
    case X86_SUBSD:
    case X86_MULSD:
    case X86_DIVSD:
        if (instruction->operand_count < 2)
            return X86_MACHINE_INVALID_INSTRUCTION;
        if (instruction->operands[0].kind == X86_OPERAND_IMMEDIATE || instruction->operands[0].kind == X86_OPERAND_LABEL)
            return X86_MACHINE_INVALID_OPERAND;
        return X86_MACHINE_OK;
    case X86_MUL:
    case X86_IDIV:
        if (instruction->operand_count != 1 || instruction->operands[0].kind == X86_OPERAND_IMMEDIATE)
            return X86_MACHINE_INVALID_OPERAND;
        return X86_MACHINE_OK;
    case X86_SHL:
    case X86_SHR:
    case X86_SAR:
        if (instruction->operand_count != 2 || instruction->operands[0].kind == X86_OPERAND_IMMEDIATE ||
            instruction->operands[1].kind != X86_OPERAND_IMMEDIATE)
            return X86_MACHINE_INVALID_OPERAND;
        return X86_MACHINE_OK;
    case X86_PUSH:
        return instruction->operand_count == 1 ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    case X86_POP:
        return instruction->operand_count == 1 && instruction->operands[0].kind == X86_OPERAND_REGISTER ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    default:
        break;
    }
    if (instruction->op >= X86_JE && instruction->op <= X86_JAE){
        return instruction->operand_count == 1 && instruction->operands[0].kind == X86_OPERAND_LABEL ? X86_MACHINE_OK : X86_MACHINE_INVALID_INSTRUCTION;
    }
    return X86_MACHINE_OK;
}
X86MachineStatus x86_machine_validate(const X86MachineModule *module, const MirRegisterPool *pool){
    if (!module)
        return X86_MACHINE_INVALID_MODULE;
    if (module->function_count && !module->functions)
        return X86_MACHINE_INVALID_MODULE;
    for (size_t f = 0; f < module->function_count; f++){
        const X86MachineFunction *function = &module->functions[f];
        if (!function->name || !function->name[0] || function->id < 0)
            return X86_MACHINE_INVALID_FUNCTION;
        for (size_t o = 0; o < f; o++){
            if (module->functions[o].id == function->id)
                return X86_MACHINE_INVALID_FUNCTION;
        }
        if (!function->block_count || !function->blocks)
            return X86_MACHINE_INVALID_BLOCK;
        for (size_t b = 0; b < function->block_count; b++){
            const X86BasicBlock *block = &function->blocks[b];
            if (block->id != (int)b || !block->instruction_count || !block->instructions)
                return X86_MACHINE_INVALID_BLOCK;
            if (block->end_index != block->start_index + block->instruction_count)
                return X86_MACHINE_INVALID_BLOCK;
            if (b && block->start_index != function->blocks[b - 1].end_index)
                return X86_MACHINE_INVALID_BLOCK;
            if (!b && block->start_index != 0)
                return X86_MACHINE_INVALID_BLOCK;
            for (size_t i = 0; i < block->instruction_count; i++){
                X86Mnemonic op = block->instructions[i].op;
                int last = i + 1 == block->instruction_count;
                if (is_terminator(op) && !last)
                    return X86_MACHINE_INVALID_BLOCK;
                if (last && !is_terminator(op))
                    return X86_MACHINE_INVALID_BLOCK;
            }
            const X86Instruction *terminator = &block->instructions[block->instruction_count - 1];
            int expected[2];
            size_t expected_count = 0;
            if (terminator->op == X86_RET){
                expected_count = 0;
            } else if (terminator->op == X86_JMP){
                if (terminator->operand_count != 1 || terminator->operands[0].label_id < 0 ||
                    (size_t)terminator->operands[0].label_id >= function->block_count)
                    return X86_MACHINE_INVALID_LABEL;
                expected[expected_count++] = terminator->operands[0].label_id;
            } else {
                if (terminator->operand_count != 1 || terminator->operands[0].label_id < 0 ||
                    (size_t)terminator->operands[0].label_id >= function->block_count)
                    return X86_MACHINE_INVALID_LABEL;
                expected[expected_count++] = terminator->operands[0].label_id;
                if (b + 1 >= function->block_count)
                    return X86_MACHINE_INVALID_BLOCK;
                if ((int)b + 1 != terminator->operands[0].label_id)
                    expected[expected_count++] = (int)b + 1;
            }
            if (block->successor_count != expected_count)
                return X86_MACHINE_INVALID_BLOCK;
            for (size_t e = 0; e < expected_count; e++){
                int found = 0;
                for (size_t s = 0; s < block->successor_count; s++){
                    if (block->successor_ids[s] == expected[e])
                        found = 1;
                }
                if (!found)
                    return X86_MACHINE_INVALID_BLOCK;
            }
            size_t expected_preds = 0;
            for (size_t p = 0; p < function->block_count; p++){
                const X86BasicBlock *pred = &function->blocks[p];
                for (size_t s = 0; s < pred->successor_count; s++){
                    if (pred->successor_ids[s] == (int)b)
                        expected_preds++;
                }
            }
            if (block->predecessor_count != expected_preds)
                return X86_MACHINE_INVALID_BLOCK;
        }
        for (size_t b = 0; b < function->block_count; b++){
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++){
                X86MachineStatus status = validate_instruction(module, function, pool, &function->blocks[b].instructions[i]);
                if (status != X86_MACHINE_OK)
                    return status;
            }
        }
    }
    return X86_MACHINE_OK;
}
const char *x86_machine_status_string(X86MachineStatus status){
    switch (status){
    case X86_MACHINE_OK: return "ok";
    case X86_MACHINE_INVALID_MODULE: return "invalid module";
    case X86_MACHINE_INVALID_FUNCTION: return "invalid function";
    case X86_MACHINE_INVALID_BLOCK: return "invalid block";
    case X86_MACHINE_INVALID_INSTRUCTION: return "invalid instruction";
    case X86_MACHINE_INVALID_OPERAND: return "invalid operand";
    case X86_MACHINE_INVALID_REGISTER: return "invalid register";
    case X86_MACHINE_INVALID_LABEL: return "invalid label";
    case X86_MACHINE_INVALID_CALL: return "invalid call";
    case X86_MACHINE_OUT_OF_MEMORY: return "out of memory";
    }
    return "invalid module";
}
