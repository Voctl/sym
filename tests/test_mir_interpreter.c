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
static void test_functions_recursion_builtins(void){
    check_three("{ fn add(a, b) { return a + b } add(19, 23) }", 42);
    check_three("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(6) }", 720);
    check_three("{ fn fib(n) { if (n < 2) { return n } return fib(n - 1) + fib(n - 2) } fib(10) }", 55);
    check_three("{ fn f(x) { return x * 2 } f(3) + f(4) + f(5) }", 24);
    check_three("{ fn even(n) { if (n == 0) { return 1 } return odd(n - 1) } fn odd(n) { if (n == 0) { return 0 } return even(n - 1) } even(10) }", 1);
    check_three("{ pow(2, 10) }", 1024);
    check_three("{ sqrt(49) + floor(2.7) }", 9);
    check_three("{ abs(0 - 5) + sin(0) + cos(0) }", 6);
}
static void test_nested_captures(void){
    check_three("{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() + inc() }", 6);
    check_three("{ let x = 10; fn getx() { return x } fn addx(y) { return x + y } getx() + addx(1) }", 21);
    check_three("{ fn outer(a) { fn inner(b) { return a + b } return inner(1) } outer(41) }", 42);
    check_three("{ let total = 0; fn add_to(n) { total = total + n; return total } add_to(10) + add_to(1) }", 21);
    check_three("{ fn make() { let n = 100; fn read() { return n } return read() } make() }", 100);
}
static void test_multiple_calls_independent(void){
    check_three("{ fn counter(start) { let c = start; fn inc() { c = c + 1; return c } inc() } counter(40) + counter(1) }", 43);
    check_three("{ fn f(x) { if (x > 0) { return f(x - 1) + 1 } return 0 } f(50) }", 50);
}
int main(void){
    test_arithmetic();
    test_variables_shadowing_assignments();
    test_branches_and_loops();
    test_functions_recursion_builtins();
    test_nested_captures();
    test_multiple_calls_independent();
    puts("mir interpreter tests passed");
    return 0;
}
