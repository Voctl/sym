#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__x86_64__) && defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#endif
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "ir.h"
#include "ir_lower.h"
#include "mir.h"
#include "mir_alloc.h"
#include "mir_lower.h"
#include "mir_rewrite.h"
#include "x86_target.h"
#include "x86_mir.h"
#include "x86_select.h"
#include "x86_frame.h"
#include "x86_abi.h"
#include "x86_emit.h"
static char *xstrdup(const char *text){ size_t n = strlen(text) + 1; char *c = malloc(n); assert(c != NULL); memcpy(c, text, n); return c; }
static X86Operand treg_op(X86Reg reg, int width, MirValueKind kind){
    X86Operand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = X86_OPERAND_REGISTER;
    operand.reg = reg;
    operand.base = (X86Reg)-1;
    operand.index = (X86Reg)-1;
    operand.width_bits = width;
    operand.virtual_register = -1;
    operand.value_kind = kind;
    return operand;
}
static X86Operand traw_reg(X86Reg reg, int width, MirValueKind kind){
    return treg_op(reg, width, kind);
}
static X86Operand tgp(X86Reg reg){
    return traw_reg(reg, 64, MIR_VALUE_INT);
}
static X86Operand tgp32(X86Reg reg){
    return traw_reg(reg, 32, MIR_VALUE_INT);
}
static X86Operand txmm(X86Reg reg){
    return traw_reg(reg, 128, MIR_VALUE_FLOAT);
}
static X86Operand tmem(X86Reg base, int64_t disp){
    X86Operand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = X86_OPERAND_MEMORY;
    operand.reg = (X86Reg)-1;
    operand.base = base;
    operand.index = (X86Reg)-1;
    operand.label_id = -1;
    operand.slot_id = -1;
    operand.scale = 1;
    operand.displacement = disp;
    operand.width_bits = 64;
    operand.virtual_register = -1;
    operand.value_kind = MIR_VALUE_INT;
    return operand;
}
static X86Operand tlabel(int label){
    X86Operand operand;
    memset(&operand, 0, sizeof(operand));
    operand.kind = X86_OPERAND_LABEL;
    operand.reg = (X86Reg)-1;
    operand.base = (X86Reg)-1;
    operand.index = (X86Reg)-1;
    operand.label_id = label;
    operand.virtual_register = -1;
    operand.value_kind = MIR_VALUE_INT;
    return operand;
}
static X86Instruction tinstr(X86Mnemonic op){
    X86Instruction instruction;
    memset(&instruction, 0, sizeof(instruction));
    instruction.op = op;
    instruction.function_id = -1;
    instruction.source_virtual_register = -1;
    instruction.source_alloc_op = -1;
    for (size_t i = 0; i < 3; i++){
        instruction.operands[i].reg = (X86Reg)-1;
        instruction.operands[i].base = (X86Reg)-1;
        instruction.operands[i].index = (X86Reg)-1;
        instruction.operands[i].label_id = -1;
        instruction.operands[i].slot_id = -1;
        instruction.operands[i].virtual_register = -1;
    }
    return instruction;
}
static X86MachineModule *single_module(X86Instruction *instructions, size_t count){
    X86MachineModule *module = calloc(1, sizeof(*module));
    assert(module != NULL);
    module->functions = calloc(1, sizeof(*module->functions));
    assert(module->functions != NULL);
    module->function_count = 1;
    X86MachineFunction *function = &module->functions[0];
    function->id = 0;
    function->lexical_parent_id = -1;
    function->name = xstrdup("main");
    assert(function->name != NULL);
    function->return_kind = MIR_VALUE_INT;
    function->blocks = calloc(1, sizeof(*function->blocks));
    assert(function->blocks != NULL);
    function->block_count = 1;
    X86BasicBlock *block = &function->blocks[0];
    block->id = 0;
    block->instructions = instructions;
    block->instruction_count = count;
    block->end_index = count;
    block->has_return = instructions[count - 1].op == X86_RET;
    block->reachable = 1;
    return module;
}
static X86EmittedModule *emit_ok(X86MachineModule *module){
    X86EmittedModule *out = NULL;
    assert(x86_emit_module(module, &out) == X86_EMIT_OK);
    assert(out != NULL && out->data != NULL);
    return out;
}
static void expect_prefix(X86EmittedModule *emitted, const uint8_t *expected, size_t count){
    assert(emitted->length >= count);
    assert(memcmp(emitted->data, expected, count) == 0);
}
#define ONE_INSTR_MODULE(var, expr) \
    X86Instruction *var = calloc(2, sizeof(X86Instruction)); \
    assert(var != NULL); \
    var[0] = expr; \
    var[1] = tinstr(X86_RET); \
    X86MachineModule *module = single_module(var, 2); \
    X86EmittedModule *emitted = NULL
static void test_exact_encodings_gp(void){
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = tgp(X86_RCX);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x48, 0x89, 0xC8, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        instrs[0].operands[0] = tgp(X86_RCX);
        instrs[0].operands[1] = tgp(X86_R8);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x4C, 0x89, 0xC1, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        instrs[0].operands[0] = tgp(X86_R8);
        instrs[0].operands[1] = tgp(X86_RCX);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x49, 0x89, 0xC8, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        instrs[0].operands[0] = tgp32(X86_RAX);
        instrs[0].operands[1] = tgp32(X86_RCX);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 32;
        static const uint8_t expected[] = {0x89, 0xC8, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOVZX));
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = tgp32(X86_RAX);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x48, 0x89, 0xC0, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1].kind = X86_OPERAND_IMMEDIATE;
        instrs[0].operands[1].reg = (X86Reg)-1;
        instrs[0].operands[1].base = (X86Reg)-1;
        instrs[0].operands[1].index = (X86Reg)-1;
        instrs[0].operands[1].width_bits = 64;
        instrs[0].operands[1].immediate = 5000000000LL;
        instrs[0].operands[1].virtual_register = -1;
        instrs[0].operands[1].value_kind = MIR_VALUE_INT;
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x48, 0xB8, 0x00, 0xF2, 0x05, 0x2A, 0x01, 0x00, 0x00, 0x00, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(5, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_PUSH);
        instrs[0].operands[0] = tgp(X86_RBP);
        instrs[0].operand_count = 1;
        instrs[1] = tinstr(X86_PUSH);
        instrs[1].operands[0] = tgp(X86_R12);
        instrs[1].operand_count = 1;
        instrs[2] = tinstr(X86_POP);
        instrs[2].operands[0] = tgp(X86_R12);
        instrs[2].operand_count = 1;
        instrs[3] = tinstr(X86_POP);
        instrs[3].operands[0] = tgp(X86_RBP);
        instrs[3].operand_count = 1;
        instrs[4] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 5);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0x55, 0x41, 0x54, 0x41, 0x5C, 0x5D, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(4, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_MOV);
        instrs[0].operands[0] = tgp(X86_RBP);
        instrs[0].operands[1] = tgp(X86_RSP);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        instrs[1] = tinstr(X86_SUB);
        instrs[1].operands[0] = tgp(X86_RSP);
        instrs[1].operands[1].kind = X86_OPERAND_IMMEDIATE;
        instrs[1].operands[1].reg = (X86Reg)-1;
        instrs[1].operands[1].base = (X86Reg)-1;
        instrs[1].operands[1].index = (X86Reg)-1;
        instrs[1].operands[1].width_bits = 64;
        instrs[1].operands[1].immediate = 24;
        instrs[1].operands[1].virtual_register = -1;
        instrs[1].operands[1].value_kind = MIR_VALUE_INT;
        instrs[1].operand_count = 2;
        instrs[1].width_bits = 64;
        instrs[2] = tinstr(X86_ADD);
        instrs[2].operands[0] = tgp(X86_RSP);
        instrs[2].operands[1] = instrs[1].operands[1];
        instrs[2].operands[1].immediate = 300;
        instrs[2].operand_count = 2;
        instrs[2].width_bits = 64;
        instrs[3] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 4);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0x48, 0x89, 0xE5, 0x48, 0x83, 0xEC, 0x18, 0x48, 0x81, 0xC4, 0x2C, 0x01, 0x00, 0x00, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(3, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_MOV);
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = tmem(X86_RBP, -8);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        instrs[1] = tinstr(X86_MOV);
        instrs[1].operands[0] = tmem(X86_RBP, -16);
        instrs[1].operands[1] = tgp(X86_RAX);
        instrs[1].operand_count = 2;
        instrs[1].width_bits = 64;
        instrs[2] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 3);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0x48, 0x8B, 0x45, 0xF8, 0x48, 0x89, 0x45, 0xF0, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(6, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_CQO);
        instrs[1] = tinstr(X86_IDIV);
        instrs[1].operands[0] = tgp(X86_RCX);
        instrs[1].operand_count = 1;
        instrs[1].width_bits = 64;
        instrs[2] = tinstr(X86_NEG);
        instrs[2].operands[0] = tgp(X86_RAX);
        instrs[2].operand_count = 1;
        instrs[2].width_bits = 64;
        instrs[3] = tinstr(X86_NOT);
        instrs[3].operands[0] = tgp(X86_RAX);
        instrs[3].operand_count = 1;
        instrs[3].width_bits = 64;
        instrs[4] = tinstr(X86_IMUL);
        instrs[4].operands[0] = tgp(X86_RAX);
        instrs[4].operands[1] = tgp(X86_RCX);
        instrs[4].operand_count = 2;
        instrs[4].width_bits = 64;
        instrs[5] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 6);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0x48, 0x99, 0x48, 0xF7, 0xF9, 0x48, 0xF7, 0xD8, 0x48, 0xF7, 0xD0, 0x48, 0x0F, 0xAF, 0xC1, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_SETE));
        instrs[0].operands[0] = treg_op(X86_RSI, 8, MIR_VALUE_INT);
        instrs[0].operand_count = 1;
        instrs[0].width_bits = 8;
        static const uint8_t expected[] = {0x40, 0x0F, 0x94, 0xC6, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_SETNE));
        instrs[0].operands[0] = treg_op(X86_R9, 8, MIR_VALUE_INT);
        instrs[0].operand_count = 1;
        instrs[0].width_bits = 8;
        static const uint8_t expected[] = {0x41, 0x0F, 0x95, 0xC1, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
}
static void test_exact_encodings_sse(void){
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOVSD));
        instrs[0].operands[0] = txmm(X86_XMM1);
        instrs[0].operands[1] = txmm(X86_XMM2);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 128;
        static const uint8_t expected[] = {0xF2, 0x0F, 0x10, 0xCA, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOVSD));
        instrs[0].operands[0] = txmm(X86_XMM2);
        instrs[0].operands[1] = tmem(X86_RBP, -8);
        instrs[0].operands[1].width_bits = 128;
        instrs[0].operands[1].value_kind = MIR_VALUE_FLOAT;
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 128;
        static const uint8_t expected[] = {0xF2, 0x0F, 0x10, 0x55, 0xF8, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(5, sizeof(X86Instruction));
        assert(instrs != NULL);
        X86Mnemonic ops[4] = {X86_ADDSD, X86_MULSD, X86_DIVSD, X86_UCOMISD};
        for (size_t i = 0; i < 4; i++){
            instrs[i] = tinstr(ops[i]);
            instrs[i].operands[0] = txmm(X86_XMM1);
            instrs[i].operands[1] = txmm(X86_XMM2);
            instrs[i].operand_count = 2;
            instrs[i].width_bits = 128;
        }
        instrs[4] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 5);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {
            0xF2, 0x0F, 0x58, 0xCA, 0xF2, 0x0F, 0x59, 0xCA,
            0xF2, 0x0F, 0x5E, 0xCA, 0x66, 0x0F, 0x2E, 0xCA, 0xC3
        };
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(5, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_XORPS);
        instrs[0].operands[0] = txmm(X86_XMM3);
        instrs[0].operands[1] = txmm(X86_XMM3);
        instrs[0].operand_count = 2;
        instrs[1] = tinstr(X86_XORPD);
        instrs[1].operands[0] = txmm(X86_XMM3);
        instrs[1].operands[1] = txmm(X86_XMM3);
        instrs[1].operand_count = 2;
        instrs[2] = tinstr(X86_ANDPD);
        instrs[2].operands[0] = txmm(X86_XMM3);
        instrs[2].operands[1] = txmm(X86_XMM4);
        instrs[2].operand_count = 2;
        instrs[3] = tinstr(X86_ORPD);
        instrs[3].operands[0] = txmm(X86_XMM3);
        instrs[3].operands[1] = txmm(X86_XMM4);
        instrs[3].operand_count = 2;
        instrs[4] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 5);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {
            0x0F, 0x57, 0xDB, 0x66, 0x0F, 0x57, 0xDB,
            0x66, 0x0F, 0x54, 0xDC, 0x66, 0x0F, 0x56, 0xDC, 0xC3
        };
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(5, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_CVTTSD2SI);
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = txmm(X86_XMM1);
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        instrs[1] = tinstr(X86_CVTSI2SD);
        instrs[1].operands[0] = txmm(X86_XMM1);
        instrs[1].operands[1] = tgp(X86_RAX);
        instrs[1].operand_count = 2;
        instrs[1].width_bits = 128;
        instrs[2] = tinstr(X86_CVTSI2SD);
        instrs[2].operands[0] = txmm(X86_XMM1);
        instrs[2].operands[1] = tgp32(X86_RAX);
        instrs[2].operand_count = 2;
        instrs[2].width_bits = 128;
        instrs[3] = tinstr(X86_MOVD);
        instrs[3].operands[0] = txmm(X86_XMM1);
        instrs[3].operands[1] = tgp32(X86_RAX);
        instrs[3].operand_count = 2;
        instrs[3].width_bits = 128;
        instrs[4] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 5);
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {
            0xF2, 0x48, 0x0F, 0x2C, 0xC1, 0xF2, 0x48, 0x0F, 0x2A, 0xC8,
            0xF2, 0x0F, 0x2A, 0xC8, 0x66, 0x0F, 0x6E, 0xC8, 0xC3
        };
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
}
static void test_branches_calls_and_constants(void){
    {
        X86MachineModule *module = calloc(1, sizeof(*module));
        assert(module != NULL);
        module->functions = calloc(1, sizeof(*module->functions));
        module->function_count = 1;
        X86MachineFunction *function = &module->functions[0];
        function->id = 0;
        function->lexical_parent_id = -1;
        function->name = xstrdup("main");
        function->return_kind = MIR_VALUE_INT;
        function->blocks = calloc(2, sizeof(*function->blocks));
        function->block_count = 2;
        function->blocks[0].id = 0;
        function->blocks[0].instructions = calloc(1, sizeof(X86Instruction));
        function->blocks[0].instructions[0] = tinstr(X86_JMP);
        function->blocks[0].instructions[0].operands[0] = tlabel(1);
        function->blocks[0].instructions[0].operand_count = 1;
        function->blocks[0].instruction_count = 1;
        function->blocks[0].end_index = 1;
        function->blocks[0].successor_ids = malloc(sizeof(int));
        function->blocks[0].successor_ids[0] = 1;
        function->blocks[0].successor_count = 1;
        function->blocks[1].id = 1;
        function->blocks[1].start_index = 1;
        function->blocks[1].instructions = calloc(1, sizeof(X86Instruction));
        function->blocks[1].instructions[0] = tinstr(X86_RET);
        function->blocks[1].instruction_count = 1;
        function->blocks[1].end_index = 2;
        function->blocks[1].has_return = 1;
        function->blocks[1].reachable = 1;
        function->blocks[0].reachable = 1;
        function->blocks[1].predecessor_ids = malloc(sizeof(int));
        function->blocks[1].predecessor_ids[0] = 0;
        function->blocks[1].predecessor_count = 1;
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0xE9, 0x00, 0x00, 0x00, 0x00, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        X86MachineModule *module = calloc(1, sizeof(*module));
        assert(module != NULL);
        module->functions = calloc(2, sizeof(*module->functions));
        module->function_count = 2;
        for (size_t f = 0; f < 2; f++){
            module->functions[f].id = (int)f;
            module->functions[f].lexical_parent_id = -1;
            module->functions[f].name = xstrdup(f == 0 ? "main" : "g");
            module->functions[f].return_kind = MIR_VALUE_INT;
            module->functions[f].blocks = calloc(1, sizeof(X86BasicBlock));
            module->functions[f].block_count = 1;
            module->functions[f].blocks[0].id = 0;
            module->functions[f].blocks[0].has_return = 1;
            module->functions[f].blocks[0].reachable = 1;
        }
        module->functions[0].blocks[0].instructions = calloc(2, sizeof(X86Instruction));
        module->functions[0].blocks[0].instructions[0] = tinstr(X86_CALL);
        module->functions[0].blocks[0].instructions[0].function_id = 1;
        module->functions[0].blocks[0].instructions[0].symbol = xstrdup("g");
        module->functions[0].blocks[0].instructions[0].operands[0] = tgp(X86_RAX);
        module->functions[0].blocks[0].instructions[0].operand_count = 1;
        module->functions[0].blocks[0].instructions[1] = tinstr(X86_RET);
        module->functions[0].blocks[0].instruction_count = 2;
        module->functions[0].blocks[0].end_index = 2;
        module->functions[1].blocks[0].instructions = calloc(1, sizeof(X86Instruction));
        module->functions[1].blocks[0].instructions[0] = tinstr(X86_RET);
        module->functions[1].blocks[0].instruction_count = 1;
        module->functions[1].blocks[0].end_index = 1;
        X86EmittedModule *emitted = emit_ok(module);
        static const uint8_t expected[] = {0xE8, 0x01, 0x00, 0x00, 0x00, 0xC3, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        assert(emitted->relocation_count >= 1);
        assert(emitted->relocations[0].type == X86_RELOC_CALL_PC32);
        assert(emitted->relocations[0].offset == 1);
        assert(emitted->relocations[0].function_id == 1);
        assert(emitted->functions[1].offset == 6);
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOVSD));
        instrs[0].operands[0] = txmm(X86_XMM1);
        instrs[0].operands[1].kind = X86_OPERAND_IMMEDIATE;
        instrs[0].operands[1].reg = (X86Reg)-1;
        instrs[0].operands[1].base = (X86Reg)-1;
        instrs[0].operands[1].index = (X86Reg)-1;
        instrs[0].operands[1].width_bits = 128;
        instrs[0].operands[1].float_value = 1.5;
        instrs[0].operands[1].virtual_register = -1;
        instrs[0].operands[1].value_kind = MIR_VALUE_FLOAT;
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 128;
        static const uint8_t expected[] = {0xF2, 0x0F, 0x10, 0x0D, 0x01, 0x00, 0x00, 0x00, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        assert(emitted->constant_count == 1);
        assert(emitted->constants[0] == 0x3FF8000000000000ULL);
        assert(emitted->length == 17);
        assert(emitted->relocation_count == 1);
        assert(emitted->relocations[0].type == X86_RELOC_CONST_PC32);
        assert(emitted->relocations[0].offset == 4);
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
}
static void test_invalid_and_large(void){
    {
        X86Instruction *instrs = calloc(2, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_IDIV);
        instrs[1] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 2);
        instrs[0].operands[0].kind = X86_OPERAND_IMMEDIATE;
        instrs[0].operands[0].reg = (X86Reg)-1;
        instrs[0].operands[0].base = (X86Reg)-1;
        instrs[0].operands[0].index = (X86Reg)-1;
        instrs[0].operands[0].width_bits = 64;
        instrs[0].operands[0].immediate = 3;
        instrs[0].operands[0].virtual_register = -1;
        instrs[0].operands[0].value_kind = MIR_VALUE_INT;
        instrs[0].operand_count = 1;
        instrs[0].width_bits = 64;
        X86EmittedModule *bad = (X86EmittedModule *)1;
        assert(x86_emit_module(module, &bad) == X86_EMIT_INVALID_OPERAND);
        assert(bad == NULL);
        x86_machine_free(module);
    }
    {
        X86Instruction *instrs = calloc(2, sizeof(X86Instruction));
        assert(instrs != NULL);
        instrs[0] = tinstr(X86_PUSH);
        instrs[1] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, 2);
        instrs[0].operands[0] = txmm(X86_XMM1);
        instrs[0].operand_count = 1;
        X86EmittedModule *bad = (X86EmittedModule *)1;
        assert(x86_emit_module(module, &bad) == X86_EMIT_INVALID_OPERAND);
        assert(bad == NULL);
        x86_machine_free(module);
    }
    {
        size_t count = 10001;
        X86Instruction *instrs = calloc(count, sizeof(X86Instruction));
        assert(instrs != NULL);
        for (size_t i = 0; i + 1 < count; i++)
            instrs[i] = tinstr(X86_NOP);
        instrs[count - 1] = tinstr(X86_RET);
        X86MachineModule *module = single_module(instrs, count);
        X86EmittedModule *emitted = emit_ok(module);
        assert(emitted->length == count);
        assert(emitted->data[0] == 0x90);
        assert(emitted->data[count - 1] == 0xC3);
        X86EmittedModule *second = emit_ok(module);
        assert(second->length == emitted->length);
        assert(memcmp(second->data, emitted->data, emitted->length) == 0);
        x86_emitted_free(emitted);
        x86_emitted_free(second);
        x86_machine_free(module);
    }
    assert(strcmp(x86_emit_status_string(X86_EMIT_OVERFLOW), "emission overflow") == 0);
}
static MirModule *lower_mir(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    assert(stmt != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    MirModule *mir = NULL;
    assert(mir_lower(module, &mir) == MIR_LOWER_OK);
    ir_module_free(module);
    return mir;
}
#if defined(__x86_64__) && defined(__linux__)
static X86EmittedModule *emit_pipeline(const char *source, MirRegisterPool *pool){
    MirModule *mir = lower_mir(source);
    MirAllocation *allocation = NULL;
    assert(mir_allocate(mir, pool, &allocation) == MIR_ALLOC_OK);
    MirAllocatedModule *allocated = NULL;
    assert(mir_rewrite_allocate(mir, pool, allocation, &allocated) == MIR_REWRITE_OK);
    X86MachineModule *machine = NULL;
    assert(x86_select_module(allocated, pool, &machine) == X86_SELECT_OK);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    assert(x86_frame_apply(machine) == X86_FRAME_OK);
    assert(x86_abi_apply(machine) == X86_ABI_OK);
    X86EmittedModule *emitted = emit_ok(machine);
    x86_machine_free(machine);
    mir_module_free(mir);
    return emitted;
}
typedef double (*DoubleFn)(void);
typedef double (*DoubleArgFn)(double);
static double call_emitted_main(X86EmittedModule *emitted, const char *name){
    size_t offset = 0;
    int found = 0;
    /* function order in emitted metadata follows module order; main is first in our pipelines */
    (void)name;
    for (size_t i = 0; i < emitted->function_count; i++){
        offset = emitted->functions[i].offset;
        found = 1;
        break;
    }
    assert(found);
    void *mem = mmap(NULL, emitted->length, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    assert(mem != MAP_FAILED);
    memcpy(mem, emitted->data, emitted->length);
    DoubleFn fn;
    void *fn_ptr = (unsigned char *)mem + offset;
    memcpy(&fn, &fn_ptr, sizeof(fn));
    double result = fn();
    munmap(mem, emitted->length);
    return result;
}
static void test_execution(void){
    MirPhysicalRegister pool_regs[] = {{X86_RCX, MIR_VALUE_INT}, {X86_RSI, MIR_VALUE_INT}, {X86_XMM1, MIR_VALUE_FLOAT}, {X86_XMM2, MIR_VALUE_FLOAT}, {X86_XMM3, MIR_VALUE_FLOAT}};
    MirRegisterPool pool = {pool_regs, 5};
    X86EmittedModule *emitted = emit_pipeline("{ let x = 10; let y = 20; x + y * 2 }", &pool);
    assert(emitted->length > 2);
    assert(emitted->data[0] == 0x55);
    assert(call_emitted_main(emitted, "main") == 50.0);
    x86_emitted_free(emitted);
    emitted = emit_pipeline("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(6) }", &pool);
    assert(call_emitted_main(emitted, "main") == 720.0);
    x86_emitted_free(emitted);
    emitted = emit_pipeline("{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() + inc() }", &pool);
    assert(call_emitted_main(emitted, "main") == 6.0);
    x86_emitted_free(emitted);
}
#endif
static void test_scaled_addressing(void){
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        X86Operand mem = tmem(X86_RCX, 0);
        mem.index = X86_RDX;
        mem.scale = 8;
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = mem;
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x48, 0x8B, 0x44, 0xD1, 0x00, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
    {
        ONE_INSTR_MODULE(instrs, tinstr(X86_MOV));
        X86Operand mem = tmem(X86_R8, 32);
        mem.index = X86_R9;
        mem.scale = 4;
        instrs[0].operands[0] = tgp(X86_RAX);
        instrs[0].operands[1] = mem;
        instrs[0].operand_count = 2;
        instrs[0].width_bits = 64;
        static const uint8_t expected[] = {0x4B, 0x8B, 0x44, 0x88, 0x20, 0xC3};
        emitted = emit_ok(module); expect_prefix(emitted, expected, sizeof(expected));
        x86_emitted_free(emitted);
        x86_machine_free(module);
    }
}
int main(void){
    test_exact_encodings_gp();
    test_scaled_addressing();
    test_exact_encodings_sse();
    test_branches_calls_and_constants();
    test_invalid_and_large();
#if defined(__x86_64__) && defined(__linux__)
    test_execution();
#endif
    puts("x86 emitter tests passed");
    return 0;
}
