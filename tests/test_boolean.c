#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "eval.h"
#include "environment.h"
#include "simplify.h"
#include "differentiate.h"
#include "ast_print.h"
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
static Expr *parse_expr(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    return expr;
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
static void test_literals(void){
    check("true", 1);
    check("false", 0);
}
static void test_not(void){
    check("!true", 0);
    check("!false", 1);
    check("!0", 1);
    check("!1", 0);
    check("!5", 0);
    check("!!true", 1);
    check("!!0", 0);
    Expr *expr = parse_expr("!x");
    assert(expr->kind == EXPR_UNARY);
    assert(expr->as.unary.op == UNARY_NOT);
    expr_free(expr);
}
static void test_and_or(void){
    check("true && true", 1);
    check("true && false", 0);
    check("false && true", 0);
    check("false && false", 0);
    check("true || true", 1);
    check("true || false", 1);
    check("false || true", 1);
    check("false || false", 0);
}
static void test_truthiness(void){
    check("2 && 3", 1);
    check("2 && 0", 0);
    check("0 || -5", 1);
    check("-1 || 0", 1);
    check("0.5 && true", 1);
    check("!0.5", 0);
    check("!(-2)", 0);
}
static void test_short_circuit(void){
    check("false && undefined_symbol", 0);
    check("true || undefined_symbol", 1);
    check("false && (1 / 0)", 0);
    check("true || (1 / 0)", 1);
    check("false && unknown_function(1)", 0);
    check("0 && sqrt(-1)", 0);
    check("1 || sqrt(-1)", 1);
}
static void test_right_operand_evaluated_when_needed(void){
    check_status("true && undefined_symbol", EVAL_UNDEFINED_SYMBOL);
    check_status("false || undefined_symbol", EVAL_UNDEFINED_SYMBOL);
    check_status("true && (1 / 0)", EVAL_DIVISION_BY_ZERO);
    check_status("false || (1 / 0)", EVAL_DIVISION_BY_ZERO);
    check_status("!undefined_symbol", EVAL_UNDEFINED_SYMBOL);
    check_status("undefined_symbol && false", EVAL_UNDEFINED_SYMBOL);
}
static void test_precedence(void){
    check("true || false && false", 1);
    check("false && true || true", 1);
    check("true || true && false", 1);
    check("false || true && false", 0);
    check("1 + 1 == 2 && 2 * 3 == 6", 1);
    check("1 == 2 || 3 == 3 && false", 0);
}
static void test_precedence_structure(void){
    Expr *expr = parse_expr("a || b && c");
    assert(expr->kind == EXPR_BINARY && expr->as.binary.op == BINARY_OR);
    assert(expr->as.binary.right->kind == EXPR_BINARY);
    assert(expr->as.binary.right->as.binary.op == BINARY_AND);
    expr_free(expr);
    expr = parse_expr("a && b || c");
    assert(expr->as.binary.op == BINARY_OR);
    assert(expr->as.binary.left->as.binary.op == BINARY_AND);
    expr_free(expr);
    expr = parse_expr("!a == b");
    assert(expr->as.binary.op == BINARY_EQ);
    assert(expr->as.binary.left->kind == EXPR_UNARY);
    assert(expr->as.binary.left->as.unary.op == UNARY_NOT);
    expr_free(expr);
}
static void test_nested(void){
    check("!(true && false)", 1);
    check("!(false || false)", 1);
    check("!!(true || false)", 1);
    check("(true || false) && (false || true)", 1);
    check("!((1 < 2) && (3 < 4))", 0);
    check("((true))", 1);
}
static void test_comparison_combinations(void){
    check("1 < 2 && 2 < 3", 1);
    check("1 < 2 && 3 < 2", 0);
    check("1 > 2 || 3 > 2", 1);
    check("!(1 == 1)", 0);
    check("!2 == 1", 0);
    check("!(2 == 1)", 1);
    check("1 <= 1 && 2 >= 2 && 1 != 2", 1);
    check("true == 1 && false == 0", 1);
}
static void test_invalid_expressions(void){
    const char *sources[] = {
        "!", "true &&", "&& true", "true ||", "|| false",
        "true & false", "true | false", "true &&& false",
        "true false", "()", "true && !", "!"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_chained_operators(void){
    check("true && true && true", 1);
    check("true && true && false", 0);
    check("false || false || true", 1);
    check("false || false || false", 0);
    Expr *expr = parse_expr("a && b && c");
    assert(expr->as.binary.op == BINARY_AND);
    assert(expr->as.binary.left->as.binary.op == BINARY_AND);
    expr_free(expr);
    expr = parse_expr("a || b || c");
    assert(expr->as.binary.op == BINARY_OR);
    assert(expr->as.binary.left->as.binary.op == BINARY_OR);
    expr_free(expr);
}
static void test_with_variables(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 5", &result) == EVAL_OK);
    assert(run(&env, "x > 3 && x < 10", &result) == EVAL_OK && result == 1);
    assert(run(&env, "x > 3 && x < 4", &result) == EVAL_OK && result == 0);
    assert(run(&env, "let flag = true && false", &result) == EVAL_OK && result == 0);
    assert(run(&env, "flag || x == 5", &result) == EVAL_OK && result == 1);
    assert(run(&env, "!flag", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_in_user_function(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn in_range(x) = x >= 0 && x <= 10", &result) == EVAL_OK);
    assert(run(&env, "in_range(5)", &result) == EVAL_OK && result == 1);
    assert(run(&env, "in_range(50)", &result) == EVAL_OK && result == 0);
    assert(run(&env, "fn both(a, b) = a && b", &result) == EVAL_OK);
    assert(run(&env, "both(true, !false)", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_simplify_boolean(void){
    const struct { const char *source; double expected; } cases[] = {
        {"true", 1}, {"false", 0},
        {"!true", 0}, {"!false", 1}, {"!0", 1}, {"!5", 0},
        {"true && false", 0}, {"true || false", 1},
        {"1 && 2", 1}, {"0 || 0", 0}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++){
        Expr *expr = parse_expr(cases[i].source);
        Expr *result = expr_simplify(expr);
        assert(result != NULL && (result->kind == EXPR_NUMBER || result->kind == EXPR_BOOL));
        assert((result->kind == EXPR_BOOL ? (double)result->as.boolean.value : strtod(result->as.number.lexeme, NULL)) == cases[i].expected);
        expr_free(expr);
        expr_free(result);
    }
}
static void test_simplify_preserves_symbolic_logical(void){
    Expr *expr = parse_expr("!x");
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_UNARY);
    assert(result->as.unary.op == UNARY_NOT);
    expr_free(expr);
    expr_free(result);
    expr = parse_expr("true && x");
    result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_BINARY);
    assert(result->as.binary.op == BINARY_AND);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", 2));
    double value = 0;
    assert(eval_expression(result, &env, &value) == EVAL_OK && value == 1);
    environment_free(&env);
    expr_free(expr);
    expr_free(result);
}
static void test_differentiation_interaction(void){
    Expr *result = NULL;
    Expr *expr = parse_expr("true");
    assert(expr_differentiate(expr, "x", &result) == DIFF_OK);
    assert(result != NULL && result->kind == EXPR_NUMBER);
    assert(strtod(result->as.number.lexeme, NULL) == 0);
    expr_free(expr);
    expr_free(result);
    const char *sources[] = {"!x", "x && true", "x || false", "x < 1"};
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++){
        result = (Expr *)1;
        expr = parse_expr(sources[i]);
        assert(expr_differentiate(expr, "x", &result) == DIFF_UNSUPPORTED_EXPRESSION);
        assert(result == NULL);
        expr_free(expr);
    }
}
static void test_lexer_tokens(void){
    Lexer lexer;
    lexer_init(&lexer, "! && || != true false truex");
    assert(lexer_next_token(&lexer).kind == TOKEN_NOT);
    assert(lexer_next_token(&lexer).kind == TOKEN_AND);
    assert(lexer_next_token(&lexer).kind == TOKEN_OR);
    assert(lexer_next_token(&lexer).kind == TOKEN_NEQ);
    assert(lexer_next_token(&lexer).kind == TOKEN_TRUE);
    assert(lexer_next_token(&lexer).kind == TOKEN_FALSE);
    assert(lexer_next_token(&lexer).kind == TOKEN_IDENT);
    lexer_init(&lexer, "&");
    assert(lexer_next_token(&lexer).kind == TOKEN_INVALID);
    lexer_init(&lexer, "|");
    assert(lexer_next_token(&lexer).kind == TOKEN_INVALID);
}
static void test_printing(void){
    const struct { const char *source; const char *expected; } cases[] = {
        {"!x", "!x"},
        {"x && y", "x && y"},
        {"x || y && z", "x || y && z"},
        {"(x || y) && z", "(x || y) && z"},
        {"!(x && y)", "!(x && y)"},
        {"(1 < 2) && (3 < 4)", "1 < 2 && 3 < 4"},
        {"!(x == y)", "!(x == y)"}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++){
        Expr *expr = parse_expr(cases[i].source);
        FILE *file = tmpfile();
        assert(file != NULL);
        expr_print(file, expr);
        rewind(file);
        char buffer[128];
        size_t length = fread(buffer, 1, sizeof(buffer) - 1, file);
        buffer[length] = '\0';
        assert(strcmp(buffer, cases[i].expected) == 0);
        fclose(file);
        expr_free(expr);
    }
}
static void test_short_circuit_nested(void){
    check("false && (true || undefined_symbol)", 0);
    check("true || (false && undefined_symbol)", 1);
    check("(false && undefined_symbol) || true", 1);
    check("(true || undefined_symbol) && false", 0);
    check("false && undefined_symbol || true", 1);
}
static void test_not_with_other_unary(void){
    check("-1 && true", 1);
    check("!-1", 0);
    check("-!0", -1);
    check("!2 ^ 2", 0);
    check("!true == false", 1);
}
static void test_arithmetic_operands(void){
    check("1 + 2 - 3 && true", 0);
    check("(1 + 2 - 3) || true", 1);
    check("2 * 0 || 3 + 4 == 7", 1);
    check("10 / 2 == 5 && !(10 / 2 == 6)", 1);
    check("2 ^ 3 == 8 && true", 1);
}
static void test_boolean_arguments(void){
    check("sqrt(true)", 1);
    check("sin(false)", 0);
    check("abs(false)", 0);
    check("pow(2, true)", 2);
    check("pow(2, false)", 1);
}
static void test_boolean_arithmetic(void){
    check("true + true", 2);
    check("true * 5", 5);
    check("false - 1", -1);
    check("true + false", 1);
}
static void test_simplify_nested(void){
    const char *sources[] = {"!!true", "!(true && false)", "(true || false) && true"};
    const double expected[] = {1, 1, 1};
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++){
        Expr *expr = parse_expr(sources[i]);
        Expr *result = expr_simplify(expr);
        assert(result != NULL && result->kind == EXPR_NUMBER);
        assert(strtod(result->as.number.lexeme, NULL) == expected[i]);
        expr_free(expr);
        expr_free(result);
    }
}
static void test_more_invalid_expressions(void){
    const char *sources[] = {
        "true &&&false", "!!!", "true && (false", "!)", "true ||| false", "&&", "||"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++)
        check_status(sources[i], EVAL_INVALID_EXPRESSION);
}
static void test_without_spaces(void){
    check("true&&false", 0);
    check("true ||false", 1);
    check("!true", 0);
    check("1<2&&2<3", 1);
    check("!(1==2)", 1);
}
static void test_short_circuit_function_calls(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn explode() = undefined_symbol", &result) == EVAL_OK);
    assert(run(&env, "false && explode()", &result) == EVAL_OK && result == 0);
    assert(run(&env, "true || explode()", &result) == EVAL_OK && result == 1);
    assert(run(&env, "true && explode()", &result) == EVAL_UNDEFINED_SYMBOL);
    assert(run(&env, "let skipped = false && explode()", &result) == EVAL_OK && result == 0);
    environment_free(&env);
}
static void test_de_morgan(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    const double values[] = {0, 1, 2, -3};
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++){
        for (size_t j = 0; j < sizeof(values) / sizeof(values[0]); j++){
            assert(environment_set(&env, "a", values[i]));
            assert(environment_set(&env, "b", values[j]));
            assert(run(&env, "!(a && b) == (!a || !b)", &result) == EVAL_OK && result == 1);
            assert(run(&env, "!(a || b) == (!a && !b)", &result) == EVAL_OK && result == 1);
        }
    }
    environment_free(&env);
}
static void test_not_precedence_over_and(void){
    check("!false && false", 0);
    check("!false && true", 1);
    check("!true || true", 1);
    check("!(false && false)", 1);
}
static void test_comparison_with_boolean_results(void){
    check("1 < 2 == true", 1);
    check("1 == 1 == true", 1);
    check("(1 < 2) == true", 1);
    check("(true && true) == true", 1);
    check("(true && false) == false", 1);
}
static void test_boolean_prefixed_identifiers(void){
    check_status("truex", EVAL_UNDEFINED_SYMBOL);
    check_status("falsey", EVAL_UNDEFINED_SYMBOL);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let truex = 3", &result) == EVAL_OK);
    assert(run(&env, "truex == 3 && true", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
static void test_long_chains(void){
    char buffer[1024];
    strcpy(buffer, "true");
    for (int i = 0; i < 50; i++)
        strcat(buffer, " && true");
    check(buffer, 1);
    strcpy(buffer, "false");
    for (int i = 0; i < 50; i++)
        strcat(buffer, " || false");
    strcat(buffer, " || true");
    check(buffer, 1);
}
static void test_statement_forms(void){
    check("true;", 1);
    check("!false;", 1);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let ready = true && false;", &result) == EVAL_OK && result == 0);
    assert(run(&env, "ready || true;", &result) == EVAL_OK && result == 1);
    environment_free(&env);
}
int main(void){
    test_literals();
    test_not();
    test_and_or();
    test_truthiness();
    test_short_circuit();
    test_right_operand_evaluated_when_needed();
    test_precedence();
    test_precedence_structure();
    test_nested();
    test_comparison_combinations();
    test_invalid_expressions();
    test_chained_operators();
    test_with_variables();
    test_in_user_function();
    test_simplify_boolean();
    test_simplify_preserves_symbolic_logical();
    test_differentiation_interaction();
    test_lexer_tokens();
    test_printing();
    test_short_circuit_nested();
    test_not_with_other_unary();
    test_arithmetic_operands();
    test_boolean_arguments();
    test_boolean_arithmetic();
    test_simplify_nested();
    test_more_invalid_expressions();
    test_without_spaces();
    test_short_circuit_function_calls();
    test_de_morgan();
    test_not_precedence_over_and();
    test_comparison_with_boolean_results();
    test_boolean_prefixed_identifiers();
    test_long_chains();
    test_statement_forms();
    puts("boolean tests passed");
    return 0;
}
