#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "environment.h"
#include "eval.h"
#include "ir.h"
#include "ir_lower.h"
#include "ir_interpreter.h"
#include "mir.h"
#include "mir_lower.h"
#include "mir_interpreter.h"
static Stmt *parse_stmt(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    assert(stmt != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    return stmt;
}
typedef struct {
    EvalStatus ast_status;
    IrInterpreterStatus ir_status;
    MirInterpreterStatus mir_status;
    double ast_result;
    double ir_result;
    double mir_result;
} TripleResult;
static TripleResult run_three(const char *source){
    Stmt *stmt = parse_stmt(source);
    TripleResult out;
    memset(&out, 0, sizeof(out));
    Environment env;
    environment_init(&env);
    out.ast_status = eval_statement(stmt, &env, &out.ast_result);
    environment_free(&env);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    out.ir_status = ir_interpret(module, &out.ir_result);
    MirModule *mir = NULL;
    assert(mir_lower(module, &mir) == MIR_LOWER_OK);
    out.mir_status = mir_interpret(mir, &out.mir_result);
    mir_module_free(mir);
    ir_module_free(module);
    stmt_free(stmt);
    return out;
}
static void check_three(const char *source, double expected){
    TripleResult result = run_three(source);
    assert(result.ast_status == EVAL_OK);
    assert(result.ir_status == IR_INTERPRETER_OK);
    assert(result.mir_status == MIR_INTERPRETER_OK);
    assert(result.ast_result == expected);
    assert(result.ir_result == expected);
    assert(result.mir_result == expected);
}
static void test_arithmetic(void){
    check_three("42", 42);
    check_three("{ let x = 10; let y = 20; x + y * 2 }", 50);
    check_three("{ 2 + 3 * 4 - 1 }", 13);
    check_three("{ -5 + +3 }", -2);
    check_three("{ 7 / 2 }", 3.5);
    check_three("{ 2 ^ 10 }", 1024);
    check_three("{ let x = 5; -x * 2 }", -10);
}
static void test_variables_shadowing_assignments(void){
    check_three("{ let x = 1; { let x = 2 }; x }", 1);
    check_three("{ let x = 1; { x = 2 }; x }", 2);
    check_three("{ let x = 1; let x = 5; x }", 5);
    check_three("{ let x = 1; x = x + 4; x }", 5);
    check_three("{ let x = 3; { let y = x + 1; { let x = y * 2 }; x } }", 3);
}
static void test_branches_and_loops(void){
    check_three("{ let x = 5; if (x > 3) { x = 1 } else { x = 2 } x }", 1);
    check_three("{ let x = 1; if (x > 3) { x = 1 } else { x = 2 } x }", 2);
    check_three("{ let x = 2; if (x == 1) { x = 10 } else if (x == 2) { x = 20 } else { x = 30 } x }", 20);
    check_three("{ let i = 0; let acc = 0; while (i < 5) { acc = acc + i; i = i + 1 } acc }", 10);
    check_three("{ let i = 0; while (i < 3) { i = i + 1 } i }", 3);
    check_three("{ let x = 1 < 2 == true; let y = !false && true || false; x + y }", 2);
}
int main(void){
    test_arithmetic();
    test_variables_shadowing_assignments();
    puts("mir interpreter tests passed");
    return 0;
}
