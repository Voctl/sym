#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "eval.h"
#include "environment.h"
#include "differentiate.h"
#include "simplify.h"
#include "tokenizer.h"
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
static void test_true_false_conditions(void){
    check("if (true) { 42 }", 42);
    check("if (false) { 42 }", 0);
    Stmt *stmt = parse_stmt("if (true) { 42 }");
    assert(stmt->kind == STMT_IF);
    assert(stmt->as.if_statement.condition != NULL);
    assert(stmt->as.if_statement.then_branch != NULL);
    assert(stmt->as.if_statement.else_branch == NULL);
    stmt_free(stmt);
}
static void test_else_branch(void){
    check("if (true) { 1 } else { 2 }", 1);
    check("if (false) { 1 } else { 2 }", 2);
    check("if (0) { 1 } else { 2 }", 2);
}
static void test_comparison_conditions(void){
    check("if (1 < 2) { 10 } else { 20 }", 10);
    check("if (1 > 2) { 10 } else { 20 }", 20);
    check("if (3 == 3) { 10 }", 10);
    check("if (3 != 3) { 10 }", 0);
}
static void test_logical_conditions(void){
    check("if (!false) { 1 } else { 2 }", 1);
    check("if (true && false) { 1 } else { 2 }", 2);
    check("if (false || true) { 1 } else { 2 }", 1);
    check("if (!(1 < 2)) { 1 } else { 2 }", 2);
}
static void test_nonzero_conditions(void){
    check("if (2) { 1 } else { 0 }", 1);
    check("if (-1) { 1 } else { 0 }", 1);
    check("if (0.5) { 1 } else { 0 }", 1);
    check("if (1 - 1) { 1 } else { 0 }", 0);
}
static void test_short_circuit_conditions(void){
    check("if (false && undefined_symbol) { 1 } else { 2 }", 2);
    check("if (true || undefined_symbol) { 1 } else { 2 }", 1);
    check("if (true || (1 / 0)) { 1 }", 1);
    check("if (false && (1 / 0)) { 1 }", 0);
}
static void test_unselected_branch_not_evaluated(void){
    check("if (true) { 1 } else { undefined_symbol }", 1);
    check("if (false) { undefined_symbol } else { 2 }", 2);
    check("if (true) { 1 } else { 1 / 0 }", 1);
    check("if (false) { 1 / 0 } else { 2 }", 2);
    check("if (false) { sqrt(-1) }", 0);
}
static void test_error_propagation(void){
    check_status("if (undefined_symbol) { 1 }", EVAL_UNDEFINED_SYMBOL);
    check_status("if (1 / 0) { 1 }", EVAL_DIVISION_BY_ZERO);
    check_status("if (true) { 1 / 0 }", EVAL_DIVISION_BY_ZERO);
    check_status("if (false) { 1 } else { undefined_symbol }", EVAL_UNDEFINED_SYMBOL);
}
static void test_nested_conditionals(void){
    const char *source = "if (x > 10) { if (x > 20) { 3 } else { 2 } } else { 1 }";
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(environment_set(&env, "x", 25));
    assert(run(&env, source, &result) == EVAL_OK && result == 3);
    assert(environment_set(&env, "x", 15));
    assert(run(&env, source, &result) == EVAL_OK && result == 2);
    assert(environment_set(&env, "x", 5));
    assert(run(&env, source, &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_else_binds_to_nearest_if(void){
    check("if (true) { if (false) { 1 } else { 2 } } else { 3 }", 2);
    check("if (false) { if (true) { 1 } else { 2 } } else { 3 }", 3);
}
static void test_else_if_chain(void){
    const char *source = "if (x > 20) { 3 } else if (x > 10) { 2 } else if (x > 0) { 1 } else { 0 }";
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(environment_set(&env, "x", 25));
    assert(run(&env, source, &result) == EVAL_OK && result == 3);
    assert(environment_set(&env, "x", 15));
    assert(run(&env, source, &result) == EVAL_OK && result == 2);
    assert(environment_set(&env, "x", 5));
    assert(run(&env, source, &result) == EVAL_OK && result == 1);
    assert(environment_set(&env, "x", -5));
    assert(run(&env, source, &result) == EVAL_OK && result == 0);
    environment_free(&env);
}
static void test_if_ast_structure(void){
    Stmt *stmt = parse_stmt("if (true) { 1 } else if (false) { 2 } else { 3 }");
    assert(stmt->kind == STMT_IF);
    assert(stmt->as.if_statement.then_branch->kind == STMT_BLOCK);
    Stmt *else_branch = stmt->as.if_statement.else_branch;
    assert(else_branch != NULL && else_branch->kind == STMT_IF);
    assert(else_branch->as.if_statement.else_branch != NULL);
    assert(else_branch->as.if_statement.else_branch->kind == STMT_BLOCK);
    stmt_free(stmt);
}
static void test_branch_scope_isolation(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "if (true) { let y = 5; x + y } else { 0 }", &result) == EVAL_OK && result == 15);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_branch_shadowing(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 1", &result) == EVAL_OK);
    assert(run(&env, "if (true) { let x = 2; x } else { let x = 3; x }", &result) == EVAL_OK && result == 2);
    assert(run(&env, "if (false) { let x = 2; x } else { let x = 3; x }", &result) == EVAL_OK && result == 3);
    assert(run(&env, "x", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_if_inside_block(void){
    check("{ let x = 5; if (x > 3) { 100 } else { 200 } }", 100);
    check("{ let x = 5; if (x > 3) { 100 }; 7 }", 7);
    check("{ 7; if (false) { 100 } }", 0);
    check("{ if (true) { 9 } }", 9);
}
static void test_syntax_errors(void){
    const char *sources[] = {
        "if true { 1 }", "if (true) 1", "if (true) { 1 } else 2",
        "if () { 1 }", "if (true { 1 }", "if (true) { 1 ",
        "else { 1 }", "if (true) { 1 } else if false { 2 }",
        "if (true) { 1 } else"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_empty_branches(void){
    check("if (true) {} else { 2 }", 0);
    check("if (false) { 1 } else {}", 0);
    check("if (true) {}", 0);
}
static void test_manual_if_ownership(void){
    Stmt **then_stmts = calloc(1, sizeof(*then_stmts));
    assert(then_stmts != NULL);
    then_stmts[0] = stmt_expression(expr_number("5", 1));
    assert(then_stmts[0] != NULL);
    Stmt *then_block = stmt_block(then_stmts, 1);
    Stmt *else_block = stmt_block(NULL, 0);
    assert(then_block != NULL && else_block != NULL);
    Stmt *stmt = stmt_if(expr_number("1", 1), then_block, else_block);
    assert(stmt != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_OK && result == 5);
    environment_free(&env);
    stmt_free(stmt);
    Stmt *no_else = stmt_if(expr_number("0", 1), stmt_block(NULL, 0), NULL);
    assert(no_else != NULL);
    environment_init(&env);
    assert(eval_statement(no_else, &env, &result) == EVAL_OK && result == 0);
    environment_free(&env);
    stmt_free(no_else);
}
static void test_deep_nested_ifs(void){
    char ok[2048];
    strcpy(ok, "");
    for (int i = 0; i < 100; i++)
        strcat(ok, "if (true) { ");
    strcat(ok, "42");
    for (int i = 0; i < 100; i++)
        strcat(ok, " }");
    check(ok, 42);
}
static void test_else_if_recursion_limit(void){
    char source[8192];
    strcpy(source, "");
    for (int i = 0; i < 300; i++)
        strcat(source, "if (false) { 0 } else ");
    strcat(source, "{ 9 }");
    check_status(source, EVAL_RECURSION_LIMIT);
}
static void test_functions_with_if(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn positive(x) = x > 0", &result) == EVAL_OK);
    assert(run(&env, "if (positive(5)) { 1 } else { 0 }", &result) == EVAL_OK && result == 1);
    assert(run(&env, "{ fn double(x) = x * 2; if (double(3) == 6) { double(10) } }", &result) == EVAL_OK && result == 20);
    environment_free(&env);
}
static void test_multiline_examples(void){
    check("if (true) {\n    10 + 1\n}", 11);
    check("if (false) {\n    10 + 1\n} else {\n    10 - 1\n}", 9);
    check("if (true) {\nif (false) {\n3\n} else {\n2\n}\n} else {\n1\n}", 2);
}
static void test_condition_precedence(void){
    check("if (1 + 2 > 2 && 3 * 2 == 6) { 1 } else { 0 }", 1);
    check("if (!true == false) { 1 } else { 0 }", 1);
    check("if ((1 < 2) == true) { 1 } else { 0 }", 1);
    check("if (2 ^ 3 == 8) { 1 } else { 0 }", 1);
}
static void test_if_tokens(void){
    Lexer lexer;
    lexer_init(&lexer, "if else ifx elsey");
    assert(lexer_next_token(&lexer).kind == TOKEN_IF);
    assert(lexer_next_token(&lexer).kind == TOKEN_ELSE);
    assert(lexer_next_token(&lexer).kind == TOKEN_IDENT);
    assert(lexer_next_token(&lexer).kind == TOKEN_IDENT);
}
static void test_if_semicolons(void){
    check("if (true) { 1 };", 1);
    check("{ if (true) { 1 }; 2 }", 2);
    check("{ if (false) { 1 } else { 2 }; 3 }", 3);
}
static void test_parenthesized_conditions(void){
    check("if ((true)) { 1 } else { 0 }", 1);
    check("if ((1 + 2) == 3) { 1 } else { 0 }", 1);
    check_status("if (true)) { 1 }", EVAL_INVALID_EXPRESSION);
}
static void test_branch_error_cleanup(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 3", &result) == EVAL_OK);
    assert(run(&env, "if (true) { let y = 9; 1 / 0 }", &result) == EVAL_DIVISION_BY_ZERO);
    assert(run(&env, "x", &result) == EVAL_OK && result == 3);
    assert(run(&env, "y", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
}
static void test_if_is_not_expression(void){
    check_status("let x = if (true) { 1 }", EVAL_INVALID_EXPRESSION);
    check_status("fn f() = if (true) { 1 }", EVAL_INVALID_EXPRESSION);
    check_status("1 + if (true) { 1 }", EVAL_INVALID_EXPRESSION);
}
static void test_else_if_without_final_else(void){
    check("if (false) { 1 } else if (false) { 2 }", 0);
    check("if (false) { 1 } else if (true) { 2 }", 2);
}
static void test_null_condition_if(void){
    Stmt *stmt = stmt_if(NULL, stmt_block(NULL, 0), NULL);
    assert(stmt != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_INVALID_EXPRESSION);
    environment_free(&env);
    stmt_free(stmt);
}
static void test_repeated_parse_and_free(void){
    for (int i = 0; i < 100; i++){
        Stmt *stmt = parse_stmt("if (true) { 1 } else if (false) { 2 } else { 3 }");
        stmt_free(stmt);
    }
}
static void test_condition_uses_outer_scope(void){
    check_status("if (y > 0) { let y = 5; y }", EVAL_UNDEFINED_SYMBOL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "if (x > 5) { let x = 1; x } else { 0 }", &result) == EVAL_OK && result == 1);
    assert(run(&env, "x", &result) == EVAL_OK && result == 10);
    environment_free(&env);
}
static void test_sequential_ifs_in_block(void){
    check("{ let x = 0; if (true) { let x = 1; x }; if (true) { let x = 2; x } }", 2);
    check("{ if (false) { 1 } if (true) { 2 } }", 2);
}
static void test_comments_and_whitespace(void){
    check("if (true) { // yes\n 5 }", 5);
    check("  if   (  true  )   {   6   }  ", 6);
}
static void test_else_if_short_circuit(void){
    check("if (true) { 1 } else if (undefined_symbol) { 1 / 0 } else { 3 }", 1);
    check("if (false) { 1 } else if (true || undefined_symbol) { 2 } else { 3 }", 2);
    check("if (false) { 1 } else if (false && undefined_symbol) { 2 } else { 3 }", 3);
}
static void test_deep_nesting_recursion_limit(void){
    char source[8192];
    strcpy(source, "");
    for (int i = 0; i < 300; i++)
        strcat(source, "if (true) { ");
    strcat(source, "42");
    for (int i = 0; i < 300; i++)
        strcat(source, " }");
    check_status(source, EVAL_RECURSION_LIMIT);
}
static void test_if_inside_else_block(void){
    check("if (false) { 1 } else { if (true) { 2 } else { 3 } }", 2);
    check("if (false) { 1 } else { if (false) { 2 } }", 0);
}
static void test_symbolic_features_unaffected(void){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "x * x");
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
    check("{ let x = 3; if (x == 3) { x * x } }", 9);
}
static void test_more_syntax_errors(void){
    check_status("if (true) { 1 } else if (true) 2", EVAL_INVALID_EXPRESSION);
    check_status("if (true) { 1 } }", EVAL_INVALID_EXPRESSION);
    check_status("if true { 1 } else { 2 }", EVAL_INVALID_EXPRESSION);
}
static void test_sequential_ifs_share_outer_env(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 15", &result) == EVAL_OK);
    assert(run(&env, "if (x > 10) { x + 1 }", &result) == EVAL_OK && result == 16);
    assert(run(&env, "if (x > 20) { x + 1 } else { x - 1 }", &result) == EVAL_OK && result == 14);
    assert(run(&env, "{ let x = 100; if (x > 50) { x } }", &result) == EVAL_OK && result == 100);
    assert(run(&env, "x", &result) == EVAL_OK && result == 15);
    environment_free(&env);
}
static void test_if_in_deep_scopes(void){
    check("{ let a = 1; { let b = 2; if (a < b) { a + b * 10 } else { 0 } } }", 21);
}
static void test_manual_else_if(void){
    Stmt **exprs = calloc(1, sizeof(*exprs));
    assert(exprs != NULL);
    exprs[0] = stmt_expression(expr_number("2", 1));
    assert(exprs[0] != NULL);
    Stmt *inner_then = stmt_block(exprs, 1);
    assert(inner_then != NULL);
    Stmt *inner = stmt_if(expr_number("1", 1), inner_then, NULL);
    assert(inner != NULL);
    Stmt *outer = stmt_if(expr_number("0", 1), stmt_block(NULL, 0), inner);
    assert(outer != NULL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(outer, &env, &result) == EVAL_OK && result == 2);
    environment_free(&env);
    stmt_free(outer);
}
static void test_if_prefixed_identifiers(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let ifx = 3", &result) == EVAL_OK);
    assert(run(&env, "let elsey = 4", &result) == EVAL_OK);
    assert(run(&env, "if (ifx + elsey == 7) { ifx * elsey }", &result) == EVAL_OK && result == 12);
    environment_free(&env);
}
int main(void){
    test_true_false_conditions();
    test_else_branch();
    test_comparison_conditions();
    test_logical_conditions();
    test_nonzero_conditions();
    test_short_circuit_conditions();
    test_unselected_branch_not_evaluated();
    test_error_propagation();
    test_nested_conditionals();
    test_else_binds_to_nearest_if();
    test_else_if_chain();
    test_if_ast_structure();
    test_branch_scope_isolation();
    test_branch_shadowing();
    test_if_inside_block();
    test_syntax_errors();
    test_empty_branches();
    test_manual_if_ownership();
    test_deep_nested_ifs();
    test_else_if_recursion_limit();
    test_functions_with_if();
    test_multiline_examples();
    test_condition_precedence();
    test_if_tokens();
    test_if_semicolons();
    test_parenthesized_conditions();
    test_branch_error_cleanup();
    test_if_is_not_expression();
    test_else_if_without_final_else();
    test_null_condition_if();
    test_repeated_parse_and_free();
    test_condition_uses_outer_scope();
    test_sequential_ifs_in_block();
    test_comments_and_whitespace();
    test_else_if_short_circuit();
    test_deep_nesting_recursion_limit();
    test_if_inside_else_block();
    test_symbolic_features_unaffected();
    test_more_syntax_errors();
    test_sequential_ifs_share_outer_env();
    test_if_in_deep_scopes();
    test_manual_else_if();
    test_if_prefixed_identifiers();
    puts("if tests passed");
    return 0;
}
