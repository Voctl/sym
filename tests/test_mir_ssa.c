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
    test_invalid_input();
    puts("mir ssa tests passed");
    return 0;
}
