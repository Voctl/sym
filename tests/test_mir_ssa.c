#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "ir.h"
#include "ir_lower.h"
#include "mir.h"
#include "mir_lower.h"
#include "mir_interpreter.h"
#include "mir_ssa.h"
#include "mir_validate.h"
#include "mir_liveness.h"
#include "mir_interference.h"
static MirModule *make_mir(const char *source){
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
static size_t count_phis(const MirModule *module){
    size_t count = 0;
    for (size_t f = 0; f < module->function_count; f++){
        const MirFunction *function = &module->functions[f];
        for (size_t b = 0; b < function->block_count; b++){
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++){
                if (function->blocks[b].instructions[i].op == MIR_PHI)
                    count++;
            }
        }
    }
    return count;
}
static void check_ssa(const char *source, double expected, int expect_phi){
    MirModule *mir = make_mir(source);
    double before = 0.0;
    assert(mir_interpret(mir, &before) == MIR_INTERPRETER_OK);
    assert(before == expected);
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(mir_validate(mir) == MIR_VALID_OK);
    assert(mir_ssa_validate(mir) == MIR_SSA_OK);
    if (expect_phi)
        assert(count_phis(mir) > 0);
    double after = 0.0;
    assert(mir_interpret(mir, &after) == MIR_INTERPRETER_OK);
    assert(after == expected);
    assert(mir_ssa_eliminate_phis(mir) == MIR_SSA_OK);
    assert(count_phis(mir) == 0);
    assert(mir_validate(mir) == MIR_VALID_OK);
    assert(mir_ssa_validate(mir) == MIR_SSA_OK);
    double eliminated = 0.0;
    assert(mir_interpret(mir, &eliminated) == MIR_INTERPRETER_OK);
    assert(eliminated == expected);
    mir_module_free(mir);
}
static void test_branch_merge_phi(void){
    check_ssa("{ let x = 5; if (x > 3) { x = 1 } else { x = 2 } x }", 1, 1);
    check_ssa("{ let x = 2; if (x > 3) { x = 1 } else { x = 2 } x }", 2, 1);
    check_ssa("{ let x = 2; if (x == 1) { x = 10 } else if (x == 2) { x = 20 } else { x = 30 } x }", 20, 1);
}
static void test_loop_carried_phi(void){
    check_ssa("{ let i = 0; let acc = 0; while (i < 5) { acc = acc + i; i = i + 1 } acc }", 10, 1);
    check_ssa("{ let i = 0; while (i < 3) { i = i + 1 } i }", 3, 1);
    check_ssa("{ let i = 0; let acc = 0; while (i < 4) { let j = 0; while (j < 3) { acc = acc + 1; j = j + 1 } i = i + 1 } acc }", 12, 1);
}
static void test_parameter_seed(void){
    check_ssa("{ fn f(x) { if (x > 10) { x = x + 1 } return x } f(20) + f(5) }", 26, 1);
    check_ssa("{ fn f(x) { let y = x; if (x > 10) { y = x + 1 } return y } f(20) + f(5) }", 26, 1);
}
static void test_other_control_flow(void){
    check_ssa("{ let t = 0; for (let i = 0; i < 4; i = i + 1) { if (i == 2) { break; } t = t + 1; } t }", 2, 1);
    check_ssa("{ let t = 0; for (let i = 0; i < 6; i = i + 1) { if (i == 2) { continue; } if (i == 5) { break; } t = t + i; } t }", 8, 1);
    check_ssa("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(6) }", 720, 0);
    check_ssa("{ let x = 1; { x = 2 }; x }", 2, 0);
    check_ssa("{ let x = 10; let y = 20; x + y * 2 }", 50, 0);
}
static int set_contains(const int *values, size_t count, int value){
    for (size_t i = 0; i < count; i++){
        if (values[i] == value)
            return 1;
    }
    return 0;
}
static void test_liveness_phi_edges(void){
    MirModule *mir = make_mir("{ let i = 0; let acc = 0; while (i < 5) { acc = acc + i; i = i + 1 } acc }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    MirLiveness *live = NULL;
    assert(mir_liveness_analyze(mir, &live) == MIR_LIVENESS_OK);
    const MirFunction *function = &mir->functions[0];
    const MirFunctionLiveness *fn_live = &live->functions[0];
    int checked_phis = 0;
    for (size_t b = 0; b < function->block_count; b++){
        const MirBasicBlock *block = &function->blocks[b];
        for (size_t i = 0; i < block->instruction_count; i++){
            const MirInstruction *phi = &block->instructions[i];
            if (phi->op != MIR_PHI)
                continue;
            checked_phis++;
            const MirRegisterLiveness *dest = NULL;
            for (size_t r = 0; r < fn_live->register_count; r++){
                if (fn_live->registers[r].vreg == phi->destination)
                    dest = &fn_live->registers[r];
            }
            assert(dest != NULL && dest->has_definition && dest->segment_count > 0);
            for (size_t a = 0; a < phi->argument_count; a++){
                int pred = block->predecessor_ids[a];
                assert(pred >= 0 && (size_t)pred < fn_live->block_count);
                const MirRegisterSet *live_out = &fn_live->blocks[pred].live_out;
                assert(set_contains(live_out->registers, live_out->register_count, phi->arguments[a]));
            }
        }
    }
    assert(checked_phis >= 2);
    mir_liveness_free(live);
    MirInterference *graph = NULL;
    assert(mir_interference_build(mir, &graph) == MIR_INTERFERE_OK);
    assert(graph != NULL && graph->function_count == mir->function_count);
    mir_interference_free(graph);
    mir_module_free(mir);
}
static size_t count_op(const MirModule *module, MirOp op){
    size_t count = 0;
    for (size_t f = 0; f < module->function_count; f++){
        const MirFunction *function = &module->functions[f];
        for (size_t b = 0; b < function->block_count; b++){
            for (size_t i = 0; i < function->blocks[b].instruction_count; i++){
                if (function->blocks[b].instructions[i].op == op)
                    count++;
            }
        }
    }
    return count;
}
static void test_cse(void){
    MirModule *mir = make_mir("{ fn f(x) { return x * x + x * x } f(3) }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(count_op(mir, MIR_MUL) == 1);
    double value = 0.0;
    assert(mir_interpret(mir, &value) == MIR_INTERPRETER_OK);
    assert(value == 18);
    mir_module_free(mir);
    mir = make_mir("{ let i = 0; let a = 0; while (i < 4) { a = a + (i * i + i * i); i = i + 1 } a }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(count_op(mir, MIR_MUL) == 1);
    assert(mir_interpret(mir, &value) == MIR_INTERPRETER_OK);
    assert(value == 28);
    mir_module_free(mir);
}
static void test_constant_fold(void){
    MirModule *mir = make_mir("{ let x = 2 + 3 * 4; x + 1 }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(count_op(mir, MIR_ADD) == 0);
    assert(count_op(mir, MIR_MUL) == 0);
    double value = 0.0;
    assert(mir_interpret(mir, &value) == MIR_INTERPRETER_OK);
    assert(value == 15);
    mir_module_free(mir);
    mir = make_mir("{ let x: i64 = 2 + 3; x * 4 }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(count_op(mir, MIR_MUL) == 0);
    assert(count_op(mir, MIR_ADD) == 0);
    assert(mir_interpret(mir, &value) == MIR_INTERPRETER_OK);
    assert(value == 20);
    mir_module_free(mir);
    mir = make_mir("{ let i = 0; let a = 10; while (i < 3) { a = a + 2 * 3; i = i + 1 } a }");
    assert(mir_ssa_build(mir) == MIR_SSA_OK);
    assert(mir_interpret(mir, &value) == MIR_INTERPRETER_OK);
    assert(value == 28);
    mir_module_free(mir);
}
static void test_invalid_input(void){
    assert(mir_ssa_build(NULL) == MIR_SSA_INVALID_MODULE);
    assert(mir_ssa_validate(NULL) == MIR_SSA_INVALID_MODULE);
    MirModule *mir = make_mir("{ let x = 1; x + 1 }");
    assert(mir_ssa_validate(mir) == MIR_SSA_OK);
    mir_module_free(mir);
}
int main(void){
    test_branch_merge_phi();
    test_loop_carried_phi();
    test_parameter_seed();
    test_other_control_flow();
    test_liveness_phi_edges();
    test_cse();
    test_constant_fold();
    test_invalid_input();
    puts("mir ssa tests passed");
    return 0;
}
