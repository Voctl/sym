#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "eval.h"
#include "environment.h"
#include "tokenizer.h"
#include "differentiate.h"
#include "simplify.h"
static EvalStatus run(Environment *env, const char *source, double *result){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    if (!stmt)
        return EVAL_INVALID_EXPRESSION;
    if (parser.current.kind != TOKEN_EOF){
        stmt_free(stmt);
        return EVAL_INVALID_EXPRESSION;
    }
    EvalStatus status = eval_statement(stmt, env, result);
    stmt_free(stmt);
    return status;
}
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
static void check(const char *source, double expected){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, source, &result) == EVAL_OK);
    assert(result == expected);
    environment_free(&env);
}
static void check_status(const char *source, EvalStatus expected){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, source, &result) == expected);
    environment_free(&env);
}
static void test_return_outside_function(void){
    check_status("return 42", EVAL_RETURN);
    check_status("{ return 42 }", EVAL_RETURN);
    check_status("return", EVAL_RETURN);
    Stmt *stmt = parse_stmt("return 42");
    assert(stmt->kind == STMT_RETURN);
    stmt_free(stmt);
}
static void test_expression_bodied_preserved(void){
    check("{ fn square(x) = x ^ 2; square(5) }", 25);
}
static void test_block_bodied_return(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn answer() { return 42 }", &result) == EVAL_OK);
    assert(run(&env, "answer()", &result) == EVAL_OK && result == 42);
    assert(run(&env, "fn double(x) { return x * 2 }", &result) == EVAL_OK);
    assert(run(&env, "double(21)", &result) == EVAL_OK && result == 42);
    environment_free(&env);
}
static void test_factorial_example(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn factorial(n) { let result = 1; let i = 1; while (i <= n) { result = result * i; i = i + 1 } return result }", &result) == EVAL_OK);
    assert(run(&env, "factorial(0)", &result) == EVAL_OK && result == 1);
    assert(run(&env, "factorial(5)", &result) == EVAL_OK && result == 120);
    environment_free(&env);
}
static void test_after_return_not_executed(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let counter = 0", &result) == EVAL_OK);
    assert(run(&env, "fn f() { return 7; counter = 99 }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 7);
    assert(run(&env, "counter", &result) == EVAL_OK && result == 0);
    environment_free(&env);
}
static void test_return_nested_blocks(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f(x) { { { return x + 1 } } return 0 }", &result) == EVAL_OK);
    assert(run(&env, "f(41)", &result) == EVAL_OK && result == 42);
    environment_free(&env);
}
static void test_return_in_if(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn classify(x) { if (x > 0) { return 1 } else { return 2 } return 3 }", &result) == EVAL_OK);
    assert(run(&env, "classify(5)", &result) == EVAL_OK && result == 1);
    assert(run(&env, "classify(-5)", &result) == EVAL_OK && result == 2);
    assert(run(&env, "fn sign(x) { if (x > 0) { return 1 } else if (x < 0) { return -1 } return 0 }", &result) == EVAL_OK);
    assert(run(&env, "sign(0)", &result) == EVAL_OK && result == 0);
    assert(run(&env, "sign(-3)", &result) == EVAL_OK && result == -1);
    environment_free(&env);
}
static void test_return_in_while(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn find(n) { let i = 0; while (true) { if (i == n) { return i * 10 } i = i + 1 } return -1 }", &result) == EVAL_OK);
    assert(run(&env, "find(4)", &result) == EVAL_OK && result == 40);
    assert(run(&env, "fn never() { let i = 0; while (i < 3) { i = i + 1; return i } return 99 }", &result) == EVAL_OK);
    assert(run(&env, "never()", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_no_explicit_return(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f() { let x = 5; x + 1 }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 6);
    assert(run(&env, "fn g() { let x = 5 }", &result) == EVAL_OK);
    assert(run(&env, "g()", &result) == EVAL_OK && result == 0);
    assert(run(&env, "fn h() { }", &result) == EVAL_OK);
    assert(run(&env, "h()", &result) == EVAL_OK && result == 0);
    environment_free(&env);
}
static void test_bare_return(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f() { return; 42 }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 0);
    assert(run(&env, "fn g(cond) { if (cond) { return } return 7 }", &result) == EVAL_OK);
    assert(run(&env, "g(true)", &result) == EVAL_OK && result == 0);
    assert(run(&env, "g(false)", &result) == EVAL_OK && result == 7);
    environment_free(&env);
}
static void test_recursive_block_function(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn fib(n) { if (n < 2) { return n } return fib(n - 1) + fib(n - 2) }", &result) == EVAL_OK);
    assert(run(&env, "fib(10)", &result) == EVAL_OK && result == 55);
    environment_free(&env);
}
static void test_nested_calls_and_scope(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 100", &result) == EVAL_OK);
    assert(run(&env, "fn inner(v) { let x = v; return x + 1 }", &result) == EVAL_OK);
    assert(run(&env, "fn outer(v) { return inner(v * 2) }", &result) == EVAL_OK);
    assert(run(&env, "outer(20)", &result) == EVAL_OK && result == 41);
    assert(run(&env, "x", &result) == EVAL_OK && result == 100);
    environment_free(&env);
}
static void test_return_does_not_escape_function(void){
    check("{ fn f() { return 5 } let y = f(); y + 1 }", 6);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f() { return 5 }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 5);
    assert(run(&env, "40 + 2", &result) == EVAL_OK && result == 42);
    environment_free(&env);
}
static void test_block_function_errors(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 3", &result) == EVAL_OK);
    assert(run(&env, "fn bad() { return 1 / 0 }", &result) == EVAL_OK);
    assert(run(&env, "bad()", &result) == EVAL_DIVISION_BY_ZERO);
    assert(run(&env, "fn undef() { let y = 1; return zzz }", &result) == EVAL_OK);
    assert(run(&env, "undef()", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "x", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_syntax_errors(void){
    const char *sources[] = {
        "fn f() { return } extra }", "fn f( { return 1 }",
        "fn f() return 1", "fn f() = ", "fn f() { return 1 ",
        "{ return 1 + }"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_block_function_recursion_limit(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn loop(x) { return loop(x) }", &result) == EVAL_OK);
    assert(run(&env, "loop(1)", &result) == EVAL_RECURSION_LIMIT);
    assert(run(&env, "fn expr_loop(x) = expr_loop(x)", &result) == EVAL_OK);
    assert(run(&env, "expr_loop(1)", &result) == EVAL_RECURSION_LIMIT);
    environment_free(&env);
}
static void test_loop_limit_inside_function(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn spin() { while (true) { } }", &result) == EVAL_OK);
    assert(run(&env, "spin()", &result) == EVAL_LOOP_LIMIT);
    assert(run(&env, "fn early() { while (true) { return 3 } return 0 }", &result) == EVAL_OK);
    assert(run(&env, "early()", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_function_ast_structure(void){
    Stmt *stmt = parse_stmt("fn f(x) { return x }");
    assert(stmt->kind == STMT_FUNCTION);
    assert(stmt->as.function.body != NULL);
    assert(stmt->as.function.body->kind == STMT_BLOCK);
    assert(stmt->as.function.body->as.block.statement_count == 1);
    assert(stmt->as.function.body->as.block.statements[0]->kind == STMT_RETURN);
    stmt_free(stmt);
    stmt = parse_stmt("fn g(x) = x + 1");
    assert(stmt->as.function.body->kind == STMT_EXPRESSION);
    stmt_free(stmt);
}
static void test_manual_return_ownership(void){
    Stmt *ret = stmt_return(expr_number("8", 1));
    assert(ret != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(ret, &env, &result) == EVAL_RETURN && result == 8);
    environment_free(&env);
    stmt_free(ret);
    Stmt *bare = stmt_return(NULL);
    assert(bare != NULL);
    environment_init(&env);
    assert(eval_statement(bare, &env, &result) == EVAL_RETURN && result == 0);
    environment_free(&env);
    stmt_free(bare);
    Stmt **stmts = calloc(1, sizeof(*stmts));
    assert(stmts != NULL);
    stmts[0] = stmt_return(expr_number("3", 1));
    assert(stmts[0] != NULL);
    Stmt *fn = stmt_function("manual", 6, NULL, 0, stmt_block(stmts, 1));
    assert(fn != NULL);
    environment_init(&env);
    assert(eval_statement(fn, &env, &result) == EVAL_OK);
    assert(run(&env, "manual()", &result) == EVAL_OK && result == 3);
    environment_free(&env);
    stmt_free(fn);
}
static void test_closure_in_block(void){
    check("{ let base = 100; fn addbase(x) { return x + base } addbase(1) }", 101);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "{ let base = 100; fn addbase(x) { return x + base }; addbase(1) }", &result) == EVAL_OK && result == 101);
    assert(run(&env, "addbase(1)", &result) == EVAL_UNKNOWN_FUNCTION);
    environment_free(&env);
}
static void test_inner_return_does_not_exit_outer(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn inner() { return 1 }", &result) == EVAL_OK);
    assert(run(&env, "fn outer() { let x = inner(); x = x + 10; return x }", &result) == EVAL_OK);
    assert(run(&env, "outer()", &result) == EVAL_OK && result == 11);
    environment_free(&env);
}
static void test_return_scope_cleanup(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "fn f() { let x = 50; { let y = 60; return x + y } }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 110);
    assert(run(&env, "x", &result) == EVAL_OK && result == 1);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
}
static void test_return_expression_precedence(void){
    check("{ fn f() { return 1 + 2 * 3 } f() }", 7);
    check("{ fn f(x) { return x > 10 && x < 20 } f(15) }", 1);
    check("{ fn f() { return !false } f() }", 1);
}
static void test_function_redefinition(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f(x) = x + 1", &result) == EVAL_OK);
    assert(run(&env, "f(1)", &result) == EVAL_OK && result == 2);
    assert(run(&env, "fn f(x) { return x + 100 }", &result) == EVAL_OK);
    assert(run(&env, "f(1)", &result) == EVAL_OK && result == 101);
    assert(run(&env, "fn f(x) = x * 10", &result) == EVAL_OK);
    assert(run(&env, "f(2)", &result) == EVAL_OK && result == 20);
    environment_free(&env);
}
static void test_block_function_argument_count(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f(x) { return x }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_ARGUMENT_COUNT);
    assert(run(&env, "f(1, 2)", &result) == EVAL_ARGUMENT_COUNT);
    environment_free(&env);
}
static void test_multiline_block_function(void){
    check("{\nfn f(n) {\nlet r = 1\nlet i = 1\nwhile (i <= n) {\nr = r * i\ni = i + 1\n}\nreturn r\n}\nf(4)\n}", 24);
}
static void test_top_level_return_keeps_env(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 4", &result) == EVAL_OK);
    assert(run(&env, "{ let y = 1; return y }", &result) == EVAL_RETURN && result == 1);
    assert(run(&env, "x", &result) == EVAL_OK && result == 4);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
}
static void test_return_token(void){
    Lexer lexer;
    lexer_init(&lexer, "return returnx");
    assert(lexer_next_token(&lexer).kind == TOKEN_RETURN);
    assert(lexer_next_token(&lexer).kind == TOKEN_IDENT);
}
static void test_return_builtin_calls(void){
    check("{ fn f(x) { return sqrt(x) } f(16) }", 4);
    check("{ fn f() { return sin(0) } f() }", 0);
}
static void test_function_inside_function_body(void){
    check("{ fn outer() { fn inner(x) { return x + 1 } return inner(41) } outer() }", 42);
}
static void test_parameter_assignment_and_shadowing(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 100", &result) == EVAL_OK);
    assert(run(&env, "fn f(x) { x = x + 1; return x }", &result) == EVAL_OK);
    assert(run(&env, "f(1)", &result) == EVAL_OK && result == 2);
    assert(run(&env, "x", &result) == EVAL_OK && result == 100);
    environment_free(&env);
}
static void test_return_through_loop_and_if(void){
    check("{ fn f(n) { let i = 0; while (i < 100) { if (i == n) { return i } i = i + 1 } return -1 } f(7) }", 7);
}
static void test_symbolic_features_unaffected(void){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "sin(x)");
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, "x", &derivative) == DIFF_OK);
    Expr *simplified = expr_simplify(expr);
    assert(simplified != NULL);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", 0));
    double value = 0;
    assert(eval_expression(derivative, &env, &value) == EVAL_OK && value == 1);
    environment_free(&env);
    expr_free(expr);
    expr_free(derivative);
    expr_free(simplified);
}
static void test_repeated_parse_and_free(void){
    for (int i = 0; i < 100; i++){
        Stmt *stmt = parse_stmt("fn f(x) { if (x) { return 1 } return 0 }");
        stmt_free(stmt);
    }
}
static void test_return_prefixed_identifier(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let returnx = 3", &result) == EVAL_OK);
    assert(run(&env, "fn f() { return returnx }", &result) == EVAL_OK);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_return_in_deep_blocks(void){
    char source[2048];
    strcpy(source, "{ fn f() { ");
    for (int i = 0; i < 50; i++)
        strcat(source, "{ ");
    strcat(source, "return 42");
    for (int i = 0; i < 50; i++)
        strcat(source, " }");
    strcat(source, " } f() }");
    check(source, 42);
}
static void test_function_without_return_uses_last_value(void){
    check("{ fn count() { let i = 0; while (i < 3) { i = i + 1; i * 2 } } count() }", 6);
    check("{ fn f() { if (true) { 11 } } f() }", 11);
}
static void test_top_level_return_in_loop(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (true) { i = i + 1; return i }", &result) == EVAL_RETURN && result == 1);
    assert(run(&env, "i", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_return_not_in_expression_body(void){
    check_status("fn f() = return 1", EVAL_INVALID_EXPRESSION);
}
static void test_cloned_body_outlives_definition_stmt(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f(x) { let y = x + 1; if (y > 5) { return y } return 0 }", &result) == EVAL_OK);
    assert(run(&env, "f(10)", &result) == EVAL_OK && result == 11);
    assert(run(&env, "f(1)", &result) == EVAL_OK && result == 0);
    environment_free(&env);
}
static void test_return_semicolons(void){
    check("{ fn f() { return 5; } f() }", 5);
    check("{ fn f() { return 5 } f() }", 5);
    check("{ fn f() { return } f() }", 0);
}
static void test_gcd_block_function(void){
    check("{ fn gcd(a, b) { while (a != b) { if (a > b) { a = a - b } else { b = b - a } } return a } gcd(12, 18) }", 6);
}
int main(void){
    test_return_outside_function();
    test_expression_bodied_preserved();
    test_block_bodied_return();
    test_factorial_example();
    test_after_return_not_executed();
    test_return_nested_blocks();
    test_return_in_if();
    test_return_in_while();
    test_no_explicit_return();
    test_bare_return();
    test_recursive_block_function();
    test_nested_calls_and_scope();
    test_return_does_not_escape_function();
    test_block_function_errors();
    test_syntax_errors();
    test_block_function_recursion_limit();
    test_loop_limit_inside_function();
    test_function_ast_structure();
    test_manual_return_ownership();
    test_closure_in_block();
    test_inner_return_does_not_exit_outer();
    test_return_scope_cleanup();
    test_return_expression_precedence();
    test_function_redefinition();
    test_block_function_argument_count();
    test_multiline_block_function();
    test_top_level_return_keeps_env();
    test_return_token();
    test_return_builtin_calls();
    test_function_inside_function_body();
    test_parameter_assignment_and_shadowing();
    test_return_through_loop_and_if();
    test_symbolic_features_unaffected();
    test_repeated_parse_and_free();
    test_return_prefixed_identifier();
    test_return_in_deep_blocks();
    test_function_without_return_uses_last_value();
    test_top_level_return_in_loop();
    test_return_not_in_expression_body();
    test_cloned_body_outlives_definition_stmt();
    test_return_semicolons();
    test_gcd_block_function();
    puts("return tests passed");
    return 0;
}
