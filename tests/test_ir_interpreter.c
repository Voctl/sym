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
static double interpret_ok(const char *source){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK);
    ir_module_free(module);
    return result;
}
static double eval_ok(const char *source){
    Stmt *stmt = parse_stmt(source);
    Environment env;
    double result = 0.0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_OK);
    environment_free(&env);
    stmt_free(stmt);
    return result;
}
static void check_both(const char *source, double expected){
    assert(eval_ok(source) == expected);
    assert(interpret_ok(source) == expected);
}
static void check_ir(const char *source, double expected){
    assert(interpret_ok(source) == expected);
}
static void check_status(const char *source, IrInterpreterStatus expected){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    assert(ir_interpret(module, &result) == expected);
    ir_module_free(module);
}
static void test_constants_and_arithmetic(void){
    check_both("{ let x = 10; let y = 20; x + y * 2 }", 50);
    check_both("42", 42);
    check_both("{ 2 + 3 * 4 - 1 }", 13);
}
int main(void){
    test_constants_and_arithmetic();
    puts("ir interpreter tests passed");
    return 0;
}
