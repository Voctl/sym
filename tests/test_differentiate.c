#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "differentiate.h"
#include "environment.h"
#include "eval.h"
#include "parser.h"
static Expr *parse(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    return expr;
}
static DiffStatus differentiate(const char *source, const char *variable, Expr **result){
    Expr *expr = parse(source);
    DiffStatus status = expr_differentiate(expr, variable, result);
    expr_free(expr);
    return status;
}
static double derivative_value(const char *source, const char *variable, double x, double y){
    Expr *expr = parse(source);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, variable, &derivative) == DIFF_OK);
    assert(derivative != NULL);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", x));
    assert(environment_set(&env, "y", y));
    double value = 0;
    assert(eval_expression(derivative, &env, &value) == EVAL_OK);
    environment_free(&env);
    expr_free(expr);
    expr_free(derivative);
    return value;
}
static void check_derivative(const char *source, const char *variable, double x, double y, double expected){
    double value = derivative_value(source, variable, x, y);
    assert(fabs(value - expected) < 1e-9);
}
static void test_invalid_arguments(void){
    Expr *result = (Expr *)1;
    assert(expr_differentiate(NULL, "x", &result) == DIFF_INVALID_EXPRESSION);
    assert(result == NULL);
    Expr *expr = parse("x");
    assert(expr_differentiate(expr, NULL, &result) == DIFF_INVALID_EXPRESSION);
    assert(result == NULL);
    assert(expr_differentiate(expr, "", &result) == DIFF_INVALID_EXPRESSION);
    assert(expr_differentiate(expr, "x", NULL) == DIFF_INVALID_EXPRESSION);
    expr_free(expr);
}
static void test_constants(void){
    check_derivative("5", "x", 3, 4, 0);
    check_derivative("2.5", "x", 3, 4, 0);
    check_derivative("5", "y", 3, 4, 0);
}
static void test_variables(void){
    check_derivative("x", "x", 3, 4, 1);
    check_derivative("y", "x", 3, 4, 0);
    check_derivative("y", "y", 3, 4, 1);
    check_derivative("x", "y", 3, 4, 0);
}
static void test_unary_expressions(void){
    check_derivative("+x", "x", 3, 4, 1);
    check_derivative("-x", "x", 3, 4, -1);
    check_derivative("-5", "x", 3, 4, 0);
    check_derivative("--x", "x", 3, 4, 1);
}
static void test_addition_and_subtraction(void){
    check_derivative("x + 5", "x", 3, 4, 1);
    check_derivative("x - y", "x", 3, 4, 1);
    check_derivative("x - y", "y", 3, 4, -1);
    check_derivative("5 - x", "x", 3, 4, -1);
    check_derivative("x + y - 5", "x", 3, 4, 1);
}
static void test_product_rule(void){
    check_derivative("x * x", "x", 3, 4, 6);
    check_derivative("x * y", "x", 3, 4, 4);
    check_derivative("x * y", "y", 3, 4, 3);
    check_derivative("5 * x", "x", 3, 4, 5);
    check_derivative("(x + 1) * (x + 2)", "x", 3, 4, 9);
}
static void test_quotient_rule(void){
    check_derivative("1 / x", "x", 2, 4, -0.25);
    check_derivative("x / 2", "x", 3, 4, 0.5);
    check_derivative("x / (x + 1)", "x", 1, 4, 0.25);
    check_derivative("y / x", "x", 2, 8, -2);
}
static void test_power_rule(void){
    check_derivative("x ^ 2", "x", 3, 4, 6);
    check_derivative("x ^ 3", "x", 2, 4, 12);
    check_derivative("x ^ 1", "x", 3, 4, 1);
    check_derivative("x ^ 0", "x", 3, 4, 0);
    check_derivative("x ^ -1", "x", 2, 4, -0.25);
    check_derivative("x ^ 0.5", "x", 4, 4, 0.25);
    check_derivative("(x + 1) ^ 2", "x", 3, 4, 8);
}
static void test_power_rule_constant_exponents(void){
    check_derivative("x ^ y", "x", 2, 3, 12);
    check_derivative("(x + 1) ^ y", "x", 1, 2, 4);
    check_derivative("y ^ 2", "x", 2, 3, 0);
    Expr *result = (Expr *)1;
    assert(differentiate("x ^ x", "x", &result) == DIFF_UNSUPPORTED_EXPRESSION);
    assert(result == NULL);
    assert(differentiate("2 ^ x", "x", &result) == DIFF_UNSUPPORTED_EXPRESSION);
    assert(differentiate("x ^ (x + 1)", "x", &result) == DIFF_UNSUPPORTED_EXPRESSION);
}
static void test_sin(void){
    check_derivative("sin(x)", "x", 0, 0, 1);
    check_derivative("sin(x)", "x", 1, 0, cos(1));
    check_derivative("sin(2 * x)", "x", 0.5, 0, 2 * cos(1));
    check_derivative("sin(y)", "x", 3, 4, 0);
}
static void test_cos(void){
    check_derivative("cos(x)", "x", 0, 0, 0);
    check_derivative("cos(x)", "x", 1, 0, -sin(1));
    check_derivative("cos(3 * x)", "x", 0.5, 0, -3 * sin(1.5));
}
static void test_tan(void){
    check_derivative("tan(x)", "x", 0, 0, 1);
    check_derivative("tan(x)", "x", 0.5, 0, 1 / (cos(0.5) * cos(0.5)));
    check_derivative("tan(2 * x)", "x", 0.25, 0, 2 / (cos(0.5) * cos(0.5)));
}
static void test_sqrt(void){
    check_derivative("sqrt(x)", "x", 4, 0, 0.25);
    check_derivative("sqrt(x)", "x", 1, 0, 0.5);
    check_derivative("sqrt(4 * x)", "x", 1, 0, 1);
}
static void test_log(void){
    check_derivative("log(x)", "x", 2, 0, 0.5);
    check_derivative("log(x)", "x", 1, 0, 1);
    check_derivative("log(2 * x)", "x", 1, 0, 1);
}
static void test_log10(void){
    check_derivative("log10(x)", "x", 10, 0, 1 / (10 * log(10)));
    check_derivative("log10(x)", "x", 1, 0, 1 / log(10));
}
static void test_exp(void){
    check_derivative("exp(x)", "x", 0, 0, 1);
    check_derivative("exp(x)", "x", 1, 0, exp(1));
    check_derivative("exp(2 * x)", "x", 0.5, 0, 2 * exp(1));
}
static double get_number_value(const Expr *expr){
    assert(expr != NULL && expr->kind == EXPR_NUMBER);
    return strtod(expr->as.number.lexeme, NULL);
}
static void test_simplified_examples(void){
    Expr *derivative = NULL;
    assert(differentiate("x ^ 2", "x", &derivative) == DIFF_OK);
    assert(derivative->kind == EXPR_BINARY && derivative->as.binary.op == BINARY_MUL);
    assert(derivative->as.binary.left->kind == EXPR_NUMBER);
    assert(strcmp(derivative->as.binary.left->as.number.lexeme, "2") == 0);
    assert(derivative->as.binary.right->kind == EXPR_SYMBOL);
    assert(strcmp(derivative->as.binary.right->as.symbol.name, "x") == 0);
    expr_free(derivative);
    derivative = NULL;
    assert(differentiate("sin(x)", "x", &derivative) == DIFF_OK);
    assert(derivative->kind == EXPR_CALL);
    assert(strcmp(derivative->as.call.name, "cos") == 0);
    expr_free(derivative);
    derivative = NULL;
    assert(differentiate("x * x + 5 * x", "x", &derivative) == DIFF_OK);
    assert(derivative->kind == EXPR_BINARY && derivative->as.binary.op == BINARY_ADD);
    assert(derivative->as.binary.left->kind == EXPR_BINARY);
    assert(derivative->as.binary.left->as.binary.op == BINARY_MUL);
    assert(get_number_value(derivative->as.binary.left->as.binary.left) == 2.0);
    expr_free(derivative);
    check_derivative("x ^ 3 + 2 * x", "x", 2, 0, 14);
    check_derivative("x * x + 5 * x", "x", 3, 0, 11);
    check_derivative("5 * x", "x", 3, 0, 5);
}
static void test_unsupported_expressions(void){
    Expr *result = (Expr *)1;
    const char *sources[] = {
        "x < 1", "x == x", "x != y", "unknown(x)", "asin(x)", "abs(x)",
        "log2(x)", "floor(x)", "pow(x, 2)", "sin()", "sin(x, y)", "exp(x, y)"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++){
        assert(differentiate(sources[i], "x", &result) == DIFF_UNSUPPORTED_EXPRESSION);
        assert(result == NULL);
    }
}
static void test_chain_rule(void){
    check_derivative("sin(x ^ 2)", "x", 1, 0, 2 * cos(1));
    check_derivative("cos(x ^ 2)", "x", 1, 0, -2 * sin(1));
    check_derivative("exp(x ^ 2)", "x", 1, 0, 2 * exp(1));
    check_derivative("log(x ^ 2)", "x", 2, 0, 1);
    check_derivative("sqrt(x + 5)", "x", 4, 0, 1.0 / 6);
}
static void test_input_unchanged_and_derivative_independent(void){
    Expr *expr = parse("x * x");
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, "x", &derivative) == DIFF_OK);
    assert(expr->kind == EXPR_BINARY && expr->as.binary.op == BINARY_MUL);
    expr_free(expr);
    Environment env;
    environment_init(&env);
    assert(environment_set(&env, "x", 4));
    double value = 0;
    assert(eval_expression(derivative, &env, &value) == EVAL_OK);
    assert(value == 8);
    environment_free(&env);
    expr_free(derivative);
}
static void test_invalid_built_expressions(void){
    Expr *result = (Expr *)1;
    Expr *bad_number = expr_number("12x", 3);
    assert(bad_number != NULL);
    assert(expr_differentiate(bad_number, "x", &result) == DIFF_INVALID_EXPRESSION);
    assert(result == NULL);
    expr_free(bad_number);
    Expr *bad_unary = expr_unary(UNARY_NEGATIVE, NULL);
    assert(bad_unary != NULL);
    assert(expr_differentiate(bad_unary, "x", &result) == DIFF_INVALID_EXPRESSION);
    expr_free(bad_unary);
}
static void test_depth_limit(void){
    Expr *expr = expr_symbol("x", 1);
    assert(expr != NULL);
    for (int i = 0; i < 300; i++){
        Expr *next = expr_unary(UNARY_NEGATIVE, expr);
        assert(next != NULL);
        expr = next;
    }
    Expr *result = (Expr *)1;
    assert(expr_differentiate(expr, "x", &result) == DIFF_INVALID_EXPRESSION);
    assert(result == NULL);
    expr_free(expr);
}
static void test_status_strings(void){
    assert(strcmp(diff_status_string(DIFF_OK), "ok") == 0);
    assert(strcmp(diff_status_string(DIFF_INVALID_EXPRESSION), "invalid expression") == 0);
    assert(strcmp(diff_status_string(DIFF_UNSUPPORTED_EXPRESSION), "unsupported expression") == 0);
    assert(strcmp(diff_status_string(DIFF_OUT_OF_MEMORY), "out of memory") == 0);
    assert(diff_status_string((DiffStatus)999) != NULL);
}
static void test_multiple_variables(void){
    check_derivative("x * y + y", "x", 3, 4, 4);
    check_derivative("x * y + y", "y", 3, 4, 4);
    check_derivative("x ^ 2 * y ^ 2", "x", 3, 2, 24);
    check_derivative("x ^ 2 * y ^ 2", "y", 3, 2, 36);
}
static void test_combined_rules(void){
    check_derivative("x * x * x", "x", 2, 0, 12);
    check_derivative("(x ^ 2 + 1) ^ 3", "x", 1, 0, 24);
    check_derivative("(x + 1) / (x - 1)", "x", 2, 0, -2);
    check_derivative("x ^ 2 - 3 * x + 7", "x", 4, 0, 5);
    check_derivative("-(x ^ 2)", "x", 3, 0, -6);
}
static void test_diff_call_shape(void){
    Expr *expr = parse("diff(x ^ 2, x)");
    assert(expr->kind == EXPR_CALL);
    assert(strcmp(expr->as.call.name, "diff") == 0);
    assert(expr->as.call.argument_count == 2);
    assert(expr->as.call.arguments[1]->kind == EXPR_SYMBOL);
    assert(strcmp(expr->as.call.arguments[1]->as.symbol.name, "x") == 0);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr->as.call.arguments[0], expr->as.call.arguments[1]->as.symbol.name, &derivative) == DIFF_OK);
    assert(derivative != NULL);
    expr_free(derivative);
    expr_free(expr);
}
static void test_power_edge_cases(void){
    Expr *derivative = NULL;
    assert(differentiate("x ^ 0", "x", &derivative) == DIFF_OK);
    assert(get_number_value(derivative) == 0);
    expr_free(derivative);
    derivative = NULL;
    assert(differentiate("x ^ 1", "x", &derivative) == DIFF_OK);
    assert(get_number_value(derivative) == 1);
    expr_free(derivative);
    derivative = NULL;
    assert(differentiate("42", "x", &derivative) == DIFF_OK);
    assert(get_number_value(derivative) == 0);
    expr_free(derivative);
}
static void test_builtin_combinations(void){
    check_derivative("sin(x) + cos(x)", "x", 0, 0, 1);
    check_derivative("exp(x) * x", "x", 0, 0, 1);
    check_derivative("log(x) * x", "x", 1, 0, 1);
    check_derivative("sqrt(x) + x ^ 2", "x", 4, 0, 8.25);
}
static void test_failure_clears_result(void){
    const char *sources[] = {"x ^ x", "unknown(x)", "x < 2"};
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++){
        Expr *result = (Expr *)1;
        assert(differentiate(sources[i], "x", &result) != DIFF_OK);
        assert(result == NULL);
    }
}
static void test_deep_exponent_limit(void){
    Expr *exponent = expr_number("2", 1);
    assert(exponent != NULL);
    for (int i = 0; i < 300; i++){
        Expr *next = expr_unary(UNARY_NEGATIVE, exponent);
        assert(next != NULL);
        exponent = next;
    }
    Expr *expr = expr_binary(BINARY_POW, expr_symbol("x", 1), exponent);
    assert(expr != NULL);
    Expr *result = (Expr *)1;
    assert(expr_differentiate(expr, "x", &result) == DIFF_INVALID_EXPRESSION);
    assert(result == NULL);
    expr_free(expr);
}
int main(void){
    test_invalid_arguments();
    test_constants();
    test_variables();
    test_unary_expressions();
    test_addition_and_subtraction();
    test_product_rule();
    test_quotient_rule();
    test_power_rule();
    test_power_rule_constant_exponents();
    test_sin();
    test_cos();
    test_tan();
    test_sqrt();
    test_log();
    test_log10();
    test_exp();
    test_simplified_examples();
    test_unsupported_expressions();
    test_chain_rule();
    test_input_unchanged_and_derivative_independent();
    test_invalid_built_expressions();
    test_depth_limit();
    test_status_strings();
    test_multiple_variables();
    test_combined_rules();
    test_diff_call_shape();
    test_power_edge_cases();
    test_builtin_combinations();
    test_failure_clears_result();
    test_deep_exponent_limit();
    puts("differentiation passed");
    return 0;
}
