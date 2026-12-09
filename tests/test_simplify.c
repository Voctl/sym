#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "simplify.h"

static Expr *number(const char *value){
    return expr_number(value, strlen(value));
}

static Expr *symbol(const char *name){
    return expr_symbol(name, strlen(name));
}

static double get_number(const Expr *expr){
    assert(expr != NULL);
    assert(expr->kind == EXPR_NUMBER);
    return strtod(expr->as.number.lexeme, NULL);
}

static void test_constant_folding(void){
    Expr *expr = expr_binary(BINARY_ADD, number("2"), number("3"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && get_number(result) == 5.0);
    assert(expr->kind == EXPR_BINARY);
    expr_free(expr);
    expr_free(result);
}

static void test_add_zero(void){
    Expr *expr = expr_binary(BINARY_ADD, symbol("x"), number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_SYMBOL);
    assert(strcmp(result->as.symbol.name, "x") == 0);
    expr_free(expr);
    expr_free(result);
}

static void test_subtract_zero(void){
    Expr *expr = expr_binary(BINARY_SUB, symbol("x"), number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_SYMBOL);
    expr_free(expr);
    expr_free(result);
}

static void test_multiply_zero(void){
    Expr *expr = expr_binary(BINARY_MUL, symbol("x"), number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && get_number(result) == 0.0);
    expr_free(expr);
    expr_free(result);
}

static void test_multiply_one(void){
    Expr *expr = expr_binary(BINARY_MUL, number("1"), symbol("x"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_SYMBOL);
    expr_free(expr);
    expr_free(result);
}

static void test_same_expression_subtraction(void){
    Expr *left = expr_binary(BINARY_MUL, symbol("x"), number("2"));
    Expr *right = expr_binary(BINARY_MUL, symbol("x"), number("2"));
    Expr *expr = expr_binary(BINARY_SUB, left, right);
    Expr *result = expr_simplify(expr);
    assert(result != NULL && get_number(result) == 0.0);
    expr_free(expr);
    expr_free(result);
}

static void test_power_rules(void){
    Expr *one = expr_binary(BINARY_POW, symbol("x"), number("1"));
    Expr *zero = expr_binary(BINARY_POW, symbol("x"), number("0"));
    Expr *one_result = expr_simplify(one);
    Expr *zero_result = expr_simplify(zero);
    assert(one_result != NULL && one_result->kind == EXPR_SYMBOL);
    assert(zero_result != NULL && get_number(zero_result) == 1.0);
    expr_free(one);
    expr_free(zero);
    expr_free(one_result);
    expr_free(zero_result);
}

static void test_nested_expression(void){
    Expr *inner = expr_binary(BINARY_MUL, symbol("x"), number("1"));
    Expr *expr = expr_binary(BINARY_ADD, inner, number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_SYMBOL);
    assert(strcmp(result->as.symbol.name, "x") == 0);
    expr_free(expr);
    expr_free(result);
}

static void test_function_arguments(void){
    Expr **args = calloc(1, sizeof(*args));
    assert(args != NULL);
    args[0] = expr_binary(BINARY_MUL, symbol("x"), number("1"));
    Expr *expr = expr_call("sin", 3, args, 1);
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_CALL);
    assert(result->as.call.arguments[0]->kind == EXPR_SYMBOL);
    expr_free(expr);
    expr_free(result);
}

static void test_division_by_zero_is_preserved(void){
    Expr *expr = expr_binary(BINARY_DIV, symbol("x"), number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_BINARY);
    assert(result->as.binary.op == BINARY_DIV);
    expr_free(expr);
    expr_free(result);
}

static void test_zero_power_zero_is_preserved(void){
    Expr *expr = expr_binary(BINARY_POW, number("0"), number("0"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_BINARY);
    expr_free(expr);
    expr_free(result);
}

static void test_equal_addends(void){
    Expr *expr = expr_binary(BINARY_ADD, symbol("x"), symbol("x"));
    Expr *result = expr_simplify(expr);
    assert(result != NULL && result->kind == EXPR_BINARY);
    assert(result->as.binary.op == BINARY_MUL);
    assert(get_number(result->as.binary.left) == 2.0);
    assert(result->as.binary.right->kind == EXPR_SYMBOL);
    expr_free(expr);
    expr_free(result);
}
int main(void){
    test_constant_folding();
    test_add_zero();
    test_subtract_zero();
    test_multiply_zero();
    test_multiply_one();
    test_same_expression_subtraction();
    test_power_rules();
    test_nested_expression();
    test_function_arguments();
    test_division_by_zero_is_preserved();
    test_zero_power_zero_is_preserved();
    test_equal_addends();
    puts("symbolic simplification passed");
    return 0;
}
