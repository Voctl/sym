#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "eval.h"
#include "environment.h"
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
static void test_empty_block(void){
    check("{}", 0);
    check("{ }", 0);
}
static void test_single_expression_block(void){
    check("{ 42 }", 42);
    check("{ 1 + 2 }", 3);
}
static void test_multiple_statements(void){
    check("{ let x = 10; let y = 20; x + y }", 30);
    check("{ let x = 10 let y = 20 x + y }", 30);
}
static void test_nested_blocks(void){
    check("{ { 7 } }", 7);
    check("{ let x = 1; { let y = 2; { x + y } } }", 3);
    check("{ { { 9 } } }", 9);
}
static void test_parent_scope_and_no_leak(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "{ let y = 20; x + y }", &result) == EVAL_OK && result == 30);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
}
static void test_shadowing(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "{ let x = 20; { let y = 5; x + y } }", &result) == EVAL_OK && result == 25);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    assert(run(&env, "{ let x = 99; x }", &result) == EVAL_OK && result == 99);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_relet_same_scope(void){
    check("{ let x = 1; let x = 2; x }", 2);
    check("{ let x = 1; { let x = 2; let x = 3; x } }", 3);
}
static void test_block_result_selection(void){
    check("{ let x = 10 }", 0);
    check("{ 1; 2; 3 }", 3);
    check("{ let x = 5; x; 99 }", 99);
    check("{ 99; let x = 5 }", 99);
}
static void test_syntax_errors(void){
    const char *sources[] = {
        "{", "{ let x = 10", "{ let x = 10; x", "}", "{ 1 } }",
        "{ let x = }", "{ let = 5 }", "{{}", "{ ! }"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_evaluation_errors(void){
    check_status("{ 1 / 0 }", EVAL_DIVISION_BY_ZERO);
    check_status("{ let x = 10; x + undefined_symbol }", EVAL_UNDEFINED_SYMBOL);
    check_status("{ { 1 / 0 } }", EVAL_DIVISION_BY_ZERO);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 7", &result) == EVAL_OK);
    assert(run(&env, "{ let y = 1; 1 / 0 }", &result) == EVAL_DIVISION_BY_ZERO);
    assert(run(&env, "x", &result) == EVAL_OK && result == 7);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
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
static void test_block_ast(void){
    Stmt *stmt = parse_stmt("{ let x = 10; { x } }");
    assert(stmt->kind == STMT_BLOCK);
    assert(stmt->as.block.statement_count == 2);
    assert(stmt->as.block.statements[0]->kind == STMT_LET);
    assert(stmt->as.block.statements[1]->kind == STMT_BLOCK);
    assert(stmt->as.block.statements[1]->as.block.statement_count == 1);
    assert(stmt->as.block.statements[1]->as.block.statements[0]->kind == STMT_EXPRESSION);
    stmt_free(stmt);
    Stmt *empty = parse_stmt("{}");
    assert(empty->kind == STMT_BLOCK && empty->as.block.statement_count == 0);
    stmt_free(empty);
}
static void test_manual_block_ownership(void){
    Stmt **statements = calloc(2, sizeof(*statements));
    assert(statements != NULL);
    statements[0] = stmt_let("x", 1, expr_number("3", 1));
    statements[1] = stmt_expression(expr_symbol("x", 1));
    assert(statements[0] != NULL && statements[1] != NULL);
    Stmt *block = stmt_block(statements, 2);
    assert(block != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(block, &env, &result) == EVAL_OK && result == 3);
    assert(run(&env, "x", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
    stmt_free(block);
    Stmt *empty = stmt_block(NULL, 0);
    assert(empty != NULL);
    environment_init(&env);
    assert(eval_statement(empty, &env, &result) == EVAL_OK && result == 0);
    environment_free(&env);
    stmt_free(empty);
    stmt_free(NULL);
}
static void test_function_inside_block(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "{ fn double(x) = x * 2; double(21) }", &result) == EVAL_OK && result == 42);
    assert(run(&env, "double(1)", &result) == EVAL_UNKNOWN_FUNCTION);
    check("{ fn f(x) = x + 1; fn g(x) = f(x) * 10; g(4) }", 50);
    environment_free(&env);
}
static void test_outer_function_called_in_block(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "fn getx() = x", &result) == EVAL_OK);
    assert(run(&env, "{ let y = 5; getx() + y }", &result) == EVAL_OK && result == 15);
    assert(run(&env, "{ let x = 20; getx() }", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_sibling_blocks(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "{ let x = 1; x }", &result) == EVAL_OK && result == 1);
    assert(run(&env, "{ let x = 2; x }", &result) == EVAL_OK && result == 2);
    assert(run(&env, "x", &result) == EVAL_UNDEFINED_SYMBOL);
    check("{ { let x = 1; x } }", 1);
    environment_free(&env);
}
static void test_boolean_inside_blocks(void){
    check("{ let x = 5; x > 3 && x < 10 }", 1);
    check("{ false && undefined_symbol }", 0);
    check("{ true || undefined_symbol }", 1);
    check("{ let flag = !false; flag }", 1);
}
static void test_shadow_chains(void){
    check("{ let x = 1; { let x = 2; { let x = 3; x } } }", 3);
    check("{ let x = 1; { let x = 2; { x } } }", 2);
    check("{ let x = 1; { let y = 2; { let z = 3; x + y + z } } }", 6);
}
static void test_let_initializers(void){
    check("{ let x = 5; let y = x + 1; y }", 6);
    check("{ let x = 10; { let x = x + 1; x } }", 11);
    check_status("{ let x = x }", EVAL_UNDEFINED_SYMBOL);
}
static void test_deep_nesting(void){
    char ok[512];
    strcpy(ok, "");
    for (int i = 0; i < 100; i++)
        strcat(ok, "{ ");
    strcat(ok, "42");
    for (int i = 0; i < 100; i++)
        strcat(ok, " }");
    check(ok, 42);
    char deep[2048];
    strcpy(deep, "");
    for (int i = 0; i < 300; i++)
        strcat(deep, "{ ");
    strcat(deep, "42");
    for (int i = 0; i < 300; i++)
        strcat(deep, " }");
    check_status(deep, EVAL_RECURSION_LIMIT);
}
static void test_many_statements(void){
    char source[2048];
    strcpy(source, "{ let x = 0;");
    for (int i = 0; i < 50; i++)
        strcat(source, " let x = x + 1;");
    strcat(source, " x }");
    check(source, 50);
}
static void test_arithmetic_precedence(void){
    check("{ 2 + 3 * 4 }", 14);
    check("{ (2 + 3) * 4 }", 20);
    check("{ 2 ^ 3 ^ 2 }", 512);
    check("{ -2 ^ 2 }", -4);
}
static void test_brace_tokens(void){
    Lexer lexer;
    lexer_init(&lexer, "{ }");
    assert(lexer_next_token(&lexer).kind == TOKEN_LBRACE);
    assert(lexer_next_token(&lexer).kind == TOKEN_RBRACE);
}
static void test_nested_error_cleanup(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let top = 1", &result) == EVAL_OK);
    assert(run(&env, "{ let middle = 2; { let inner = 3; undefined_symbol } }", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "top", &result) == EVAL_OK && result == 1);
    assert(run(&env, "middle", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "inner", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
}
static void test_block_ending_with_function(void){
    check("{ fn five() = 5 }", 0);
    check("{ fn five() = 5; five() }", 5);
    check("{ 7; fn five() = 5 }", 7);
}
static void test_empty_nested_blocks(void){
    check("{ {} }", 0);
    check("{ {}; 5 }", 5);
    check("{ 5; {} }", 0);
}
static void test_block_trailing_semicolon(void){
    check("{ 42 };", 42);
    check("{ let x = 3; x };", 3);
}
static void test_symbolic_features_unaffected(void){
    check("{ let x = 2; x ^ 3 }", 8);
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "x ^ 2");
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, "x", &derivative) == DIFF_OK);
    Expr *simplified = expr_simplify(expr);
    assert(simplified != NULL);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", 3));
    double value = 0;
    assert(eval_expression(derivative, &env, &value) == EVAL_OK && value == 6);
    environment_free(&env);
    expr_free(expr);
    expr_free(derivative);
    expr_free(simplified);
}
static void test_unknown_function_in_block(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn one() = 1", &result) == EVAL_OK);
    assert(run(&env, "{ unknown_function(1) }", &result) == EVAL_UNKNOWN_FUNCTION);
    assert(run(&env, "one()", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_blocks_are_statements(void){
    check_status("sin({ 1 })", EVAL_INVALID_EXPRESSION);
    check_status("let x = { 1 }", EVAL_INVALID_EXPRESSION);
    check_status("1 + { 1 }", EVAL_INVALID_EXPRESSION);
}
static void test_multiline_examples(void){
    check("{\n    let x = 10\n    let y = 20\n    x + y\n}", 30);
    check("{\nlet x = 20\n{\nlet y = 5\nx + y\n}\n}", 25);
}
static void test_function_shadowing(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn f() = 1", &result) == EVAL_OK);
    assert(run(&env, "{ fn f() = 2; f() }", &result) == EVAL_OK && result == 2);
    assert(run(&env, "f()", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_variable_and_function_same_name(void){
    check("{ let f = 10; fn f() = 20; f + f() }", 30);
}
static void test_error_at_first_statement(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "{ undefined_symbol }", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "{ 40 + 2 }", &result) == EVAL_OK && result == 42);
    environment_free(&env);
}
static void test_comments_and_whitespace(void){
    check("{ // set x\n let x = 4; x }", 4);
    check("   {   6   }   ", 6);
}
static void test_nested_block_in_middle(void){
    check("{ let x = 1; { let y = 2; x + y }; x }", 1);
    check("{ let x = 1; { let y = 2; x + y } x }", 1);
}
static void test_more_syntax_errors(void){
    check_status("{ { 1 }", EVAL_INVALID_EXPRESSION);
    check_status("{ let x = ; }", EVAL_INVALID_EXPRESSION);
    check_status("{ fn f(x) = }", EVAL_INVALID_EXPRESSION);
}
static void test_recursive_function_in_block(void){
    check("{ fn ping(n) = n <= 0 || ping(n - 1); ping(10) }", 1);
}
static void test_nested_block_result(void){
    check("{ let x = 2; { x * 10 } }", 20);
    check("{ let x = 2; { let x = 3; x } }", 3);
}
static void test_task_scope_example(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "{ let y = 20; x + y }", &result) == EVAL_OK && result == 30);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    assert(run(&env, "{ let x = 20; { let y = 5; x + y } }", &result) == EVAL_OK && result == 25);
    environment_free(&env);
}
static void test_let_initializer_error_cleanup(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "{ let y = undefined_symbol; y }", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "x", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_newline_separated_statements(void){
    check("{\nlet x = 3\nlet y = 4\nx * y\n}", 12);
    check("{ let x = 3\nx < 5 && x > 1 }", 1);
}
static void test_environment_scope_api(void){
    Environment parent;
    Environment child;
    double value = 0;
    environment_init(&parent);
    assert(environment_set(&parent, "x", 10));
    environment_init_scope(&child, &parent);
    assert(environment_get(&child, "x", &value) && value == 10);
    assert(environment_set(&child, "x", 20));
    assert(environment_get(&child, "x", &value) && value == 20);
    assert(environment_get(&parent, "x", &value) && value == 10);
    assert(environment_set(&child, "y", 5));
    environment_free(&child);
    assert(!environment_get(&parent, "y", &value));
    environment_free(&parent);
}
static void test_block_with_null_child(void){
    Stmt **statements = calloc(1, sizeof(*statements));
    assert(statements != NULL);
    Stmt *block = stmt_block(statements, 1);
    assert(block != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(environment_set(&env, "x", 4));
    assert(eval_statement(block, &env, &result) == EVAL_INVALID_EXPRESSION);
    assert(environment_get(&env, "x", &result) && result == 4);
    environment_free(&env);
    stmt_free(block);
}
static void test_repeated_parse_and_free(void){
    for (int i = 0; i < 100; i++){
        Stmt *stmt = parse_stmt("{ let x = 1; { let y = 2; x + y } }");
        stmt_free(stmt);
    }
}
int main(void){
    test_empty_block();
    test_single_expression_block();
    test_multiple_statements();
    test_nested_blocks();
    test_parent_scope_and_no_leak();
    test_shadowing();
    test_relet_same_scope();
    test_block_result_selection();
    test_syntax_errors();
    test_evaluation_errors();
    test_block_ast();
    test_manual_block_ownership();
    test_function_inside_block();
    test_outer_function_called_in_block();
    test_sibling_blocks();
    test_boolean_inside_blocks();
    test_shadow_chains();
    test_let_initializers();
    test_deep_nesting();
    test_many_statements();
    test_arithmetic_precedence();
    test_brace_tokens();
    test_nested_error_cleanup();
    test_block_ending_with_function();
    test_empty_nested_blocks();
    test_block_trailing_semicolon();
    test_symbolic_features_unaffected();
    test_unknown_function_in_block();
    test_blocks_are_statements();
    test_multiline_examples();
    test_function_shadowing();
    test_variable_and_function_same_name();
    test_error_at_first_statement();
    test_comments_and_whitespace();
    test_nested_block_in_middle();
    test_more_syntax_errors();
    test_recursive_function_in_block();
    test_nested_block_result();
    test_task_scope_example();
    test_let_initializer_error_cleanup();
    test_newline_separated_statements();
    test_environment_scope_api();
    test_block_with_null_child();
    test_repeated_parse_and_free();
    puts("block tests passed");
    return 0;
}
