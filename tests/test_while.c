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
static void test_basic_assignment(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "x = 20", &result) == EVAL_OK && result == 20);
    assert(run(&env, "x", &result) == EVAL_OK && result == 20);
    environment_free(&env);
    Stmt *stmt = parse_stmt("x = 20");
    assert(stmt->kind == STMT_ASSIGN);
    stmt_free(stmt);
}
static void test_reassignment_and_parent_scope(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "x = 20", &result) == EVAL_OK);
    assert(run(&env, "x = x + 5", &result) == EVAL_OK && result == 25);
    assert(run(&env, "{ x = 30 }", &result) == EVAL_OK && result == 30);
    assert(run(&env, "x", &result) == EVAL_OK && result == 30);
    assert(run(&env, "{ { x = 40 } }", &result) == EVAL_OK);
    assert(run(&env, "x", &result) == EVAL_OK && result == 40);
    environment_free(&env);
}
static void test_assign_updates_nearest_binding(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "{ let x = 2; x = 99; x }", &result) == EVAL_OK && result == 99);
    assert(run(&env, "x", &result) == EVAL_OK && result == 1);
    check("{ let x = 5; { x = 6; x } }", 6);
    environment_free(&env);
}
static void test_undefined_assignment(void){
    check_status("y = 10", EVAL_UNDEFINED_SYMBOL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "{ y = 10 }", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "x", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_let_behavior_unchanged(void){
    check("{ let x = 1; let x = 2; x }", 2);
    check("{ let x = 10 }", 0);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "{ let x = 20; x }", &result) == EVAL_OK && result == 20);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_while_zero_iterations(void){
    check("while (false) { 42 }", 0);
    check("while (0) { undefined_symbol }", 0);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 10", &result) == EVAL_OK);
    assert(run(&env, "while (i < 5) { i = i + 1 }", &result) == EVAL_OK && result == 0);
    assert(run(&env, "i", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_while_iterations(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 1) { i = i + 1 }", &result) == EVAL_OK && result == 1);
    assert(run(&env, "i", &result) == EVAL_OK && result == 1);
    assert(run(&env, "while (i < 5) { i = i + 1 }", &result) == EVAL_OK && result == 5);
    assert(run(&env, "i", &result) == EVAL_OK && result == 5);
    environment_free(&env);
}
static void test_while_result_value(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 3) { i = i + 1; i * 10 }", &result) == EVAL_OK && result == 30);
    assert(run(&env, "i", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_while_logical_conditions(void){
    check("{ let i = 0; while (i < 3 && true) { i = i + 1 } i }", 3);
    check("{ let i = 0; while (!false && i < 2) { i = i + 1 } i }", 2);
    check("{ let i = 5; while (i > 10 || false) { i = i + 1 } i }", 5);
}
static void test_nested_loops(void){
    check("{ let i = 0; let total = 0; while (i < 3) { let j = 0; while (j < 3) { total = total + 1; j = j + 1 } i = i + 1 } total }", 9);
    check("{ let i = 0; let sum = 0; while (i < 4) { sum = sum + i; i = i + 1 } sum }", 6);
}
static void test_if_inside_while(void){
    check("{ let i = 0; let evens = 0; while (i < 6) { if (i == 0 || i == 2 || i == 4) { evens = evens + 1 } i = i + 1 } evens }", 3);
    check("{ let i = 0; let label = 0; while (i < 3) { if (i < 2) { label = 1 } else { label = 2 } i = i + 1 } label }", 2);
}
static void test_while_inside_if(void){
    check("{ let i = 0; if (true) { while (i < 4) { i = i + 1 } } i }", 4);
    check("{ let i = 0; if (false) { while (i < 4) { i = i + 1 } } else { i = 99 } i }", 99);
}
static void test_loop_body_scope(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 3) { let t = i * 2; i = i + 1; t }", &result) == EVAL_OK && result == 4);
    assert(run(&env, "t", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "i", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_loop_error_propagation(void){
    check_status("while (undefined_symbol) { 1 }", EVAL_UNDEFINED_SYMBOL);
    check_status("while (1 / 0) { 1 }", EVAL_DIVISION_BY_ZERO);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 5) { i = i + 1; 1 / (2 - i) }", &result) == EVAL_DIVISION_BY_ZERO);
    assert(run(&env, "i", &result) == EVAL_OK && result == 2);
    environment_free(&env);
}
static void test_infinite_loop_limit(void){
    check_status("while (true) { }", EVAL_LOOP_LIMIT);
    check_status("while (1) { let x = 1 }", EVAL_LOOP_LIMIT);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 7", &result) == EVAL_OK);
    assert(run(&env, "while (true) { i = i + 1 }", &result) == EVAL_LOOP_LIMIT);
    assert(run(&env, "i > 7", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_nested_loop_total_limit(void){
    check_status("{ let i = 0; while (i < 400) { let j = 0; while (j < 400) { j = j + 1 } i = i + 1 } }", EVAL_LOOP_LIMIT);
    check("{ let i = 0; while (i < 100) { let j = 0; while (j < 100) { j = j + 1 } i = i + 1 } i }", 100);
}
static void test_syntax_errors(void){
    const char *sources[] = {
        "while true { 1 }", "while (true) 1", "while () { 1 }",
        "while (true) { 1 ", "x + 1 = 5", "1 = 5", "x = = 5",
        "x = ", "while (true) { 1 } else { 2 }"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_invalid_assignment_targets(void){
    check_status("f(1) = 5", EVAL_INVALID_EXPRESSION);
    check_status("(x + 1) = 5", EVAL_INVALID_EXPRESSION);
    check("{ let x = 5; x == 5 }", 1);
    check("{ let x = 5; x = 5 }", 5);
}
static void test_ast_structure(void){
    Stmt *stmt = parse_stmt("while (i < 5) { i = i + 1 }");
    assert(stmt->kind == STMT_WHILE);
    assert(stmt->as.while_statement.condition != NULL);
    assert(stmt->as.while_statement.body != NULL);
    assert(stmt->as.while_statement.body->kind == STMT_BLOCK);
    assert(stmt->as.while_statement.body->as.block.statement_count == 1);
    assert(stmt->as.while_statement.body->as.block.statements[0]->kind == STMT_ASSIGN);
    stmt_free(stmt);
    stmt = parse_stmt("x = 42");
    assert(stmt->kind == STMT_ASSIGN);
    assert(strcmp(stmt->as.assign.name, "x") == 0);
    assert(stmt->as.assign.value != NULL);
    stmt_free(stmt);
}
static void test_manual_ownership(void){
    Stmt *assign = stmt_assign("x", 1, expr_number("9", 1));
    assert(assign != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(environment_set(&env, "x", 1));
    assert(eval_statement(assign, &env, &result) == EVAL_OK && result == 9);
    environment_free(&env);
    stmt_free(assign);
    Stmt *loop = stmt_while(expr_number("0", 1), stmt_block(NULL, 0));
    assert(loop != NULL);
    environment_init(&env);
    assert(eval_statement(loop, &env, &result) == EVAL_OK && result == 0);
    environment_free(&env);
    stmt_free(loop);
}
static void test_assignment_after_loop(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 3) { i = i + 1 }", &result) == EVAL_OK);
    assert(run(&env, "i = 100", &result) == EVAL_OK && result == 100);
    assert(run(&env, "i", &result) == EVAL_OK && result == 100);
    environment_free(&env);
}
static void test_countdown_loop(void){
    check("{ let i = 5; let sum = 0; while (i > 0) { sum = sum + i; i = i - 1 } sum }", 15);
}
static void test_environment_assign_api(void){
    Environment parent;
    Environment child;
    double value = 0;
    environment_init(&parent);
    assert(environment_set(&parent, "x", 1));
    environment_init_scope(&child, &parent);
    assert(environment_assign(&child, "x", 5));
    assert(environment_get(&parent, "x", &value) && value == 5);
    assert(!environment_assign(&child, "missing", 1));
    assert(environment_set(&child, "x", 9));
    assert(environment_assign(&child, "x", 7));
    assert(environment_get(&parent, "x", &value) && value == 5);
    environment_free(&child);
    environment_free(&parent);
}
static void test_functions_and_arithmetic_in_loop(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn square(x) = x * x", &result) == EVAL_OK);
    assert(run(&env, "{ let i = 1; let total = 0; while (i <= 4) { total = total + square(i); i = i + 1 } total }", &result) == EVAL_OK && result == 30);
    environment_free(&env);
}
static void test_short_circuit_in_loop(void){
    check("{ let i = 0; while (i < 3) { i = i + 1; if (false && (1 / 0)) { i = 99 } } i }", 3);
    check("{ let i = 0; while (false && undefined_symbol) { i = 99 } i }", 0);
    check("{ let i = 0; while (i < 2) { if (true || undefined_symbol) { i = i + 1 } } i }", 2);
}
static void test_symbolic_features_unaffected(void){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "x ^ 3 + 2 * x");
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, "x", &derivative) == DIFF_OK);
    Expr *simplified = expr_simplify(expr);
    assert(simplified != NULL);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", 2));
    double value = 0;
    assert(eval_expression(derivative, &env, &value) == EVAL_OK && value == 14);
    environment_free(&env);
    expr_free(expr);
    expr_free(derivative);
    expr_free(simplified);
}
static void test_large_loop_under_limit(void){
    check("{ let i = 0; while (i < 10000) { i = i + 1 } i }", 10000);
}
static void test_loop_budget_resets_between_statements(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (true) { i = i + 1 }", &result) == EVAL_LOOP_LIMIT);
    assert(run(&env, "i = 0", &result) == EVAL_OK);
    assert(run(&env, "while (i < 3) { i = i + 1 }", &result) == EVAL_OK && result == 3);
    environment_free(&env);
}
static void test_deep_nested_while_limit(void){
    char source[8192];
    strcpy(source, "");
    for (int i = 0; i < 150; i++)
        strcat(source, "while (true) { ");
    strcat(source, "42");
    for (int i = 0; i < 150; i++)
        strcat(source, " }");
    check_status(source, EVAL_RECURSION_LIMIT);
}
static void test_assign_in_deep_blocks(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "{ { { x = x + 10 } } }", &result) == EVAL_OK);
    assert(run(&env, "x", &result) == EVAL_OK && result == 11);
    environment_free(&env);
}
static void test_while_in_block_result(void){
    check("{ let i = 0; while (i < 2) { i = i + 1; i } }", 2);
    check("{ let i = 0; while (i < 2) { i = i + 1 }; 99 }", 99);
    check("while (false) { 1 };", 0);
}
static void test_assignment_is_not_expression(void){
    check_status("let x = 1; ", EVAL_OK);
    check_status("{ let x = 1; if (x = 5) { 1 } }", EVAL_INVALID_EXPRESSION);
    check_status("{ let x = 1; let y = x = 5; y }", EVAL_INVALID_EXPRESSION);
}
static void test_while_token(void){
    Lexer lexer;
    lexer_init(&lexer, "while whilex");
    assert(lexer_next_token(&lexer).kind == TOKEN_WHILE);
    assert(lexer_next_token(&lexer).kind == TOKEN_IDENT);
}
static void test_multiline_examples(void){
    check("{ let i = 0\nwhile (i < 5) {\n    i = i + 1\n}\ni }", 5);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "{\n    x = 20\n}", &result) == EVAL_OK);
    assert(run(&env, "x", &result) == EVAL_OK && result == 20);
    environment_free(&env);
}
static void test_repeated_parse_and_free(void){
    for (int i = 0; i < 100; i++){
        Stmt *stmt = parse_stmt("while (i < 3) { i = i + 1 }");
        stmt_free(stmt);
    }
}
static void test_while_prefixed_identifier(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let whilex = 1", &result) == EVAL_OK);
    assert(run(&env, "whilex = whilex + 1", &result) == EVAL_OK && result == 2);
    assert(run(&env, "while (whilex < 4) { whilex = whilex + 1 }", &result) == EVAL_OK);
    assert(run(&env, "whilex", &result) == EVAL_OK && result == 4);
    environment_free(&env);
}
int main(void){
    test_basic_assignment();
    test_reassignment_and_parent_scope();
    test_assign_updates_nearest_binding();
    test_undefined_assignment();
    test_let_behavior_unchanged();
    test_while_zero_iterations();
    test_while_iterations();
    test_while_result_value();
    test_while_logical_conditions();
    test_nested_loops();
    test_if_inside_while();
    test_while_inside_if();
    test_loop_body_scope();
    test_loop_error_propagation();
    test_infinite_loop_limit();
    test_nested_loop_total_limit();
    test_syntax_errors();
    test_invalid_assignment_targets();
    test_ast_structure();
    test_manual_ownership();
    test_assignment_after_loop();
    test_countdown_loop();
    test_environment_assign_api();
    test_functions_and_arithmetic_in_loop();
    test_short_circuit_in_loop();
    test_symbolic_features_unaffected();
    test_large_loop_under_limit();
    test_loop_budget_resets_between_statements();
    test_deep_nested_while_limit();
    test_assign_in_deep_blocks();
    test_while_in_block_result();
    test_assignment_is_not_expression();
    test_while_token();
    test_multiline_examples();
    test_repeated_parse_and_free();
    test_while_prefixed_identifier();
    puts("while tests passed");
    return 0;
}
