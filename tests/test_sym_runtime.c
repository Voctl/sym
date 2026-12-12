#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "environment.h"
#include "eval.h"
#include "../runtime/sym_runtime.c"
static int nearly(double a, double b){
    return fabs(a - b) <= 1e-12 * (1.0 + fabs(b));
}
static void test_wrappers_match_libm(void){
    double xs[] = {0.0, 0.5, 1.0, -1.5, 3.25};
    for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++){
        double x = xs[i];
        assert(nearly(sym_sin(x), sin(x)));
        assert(nearly(sym_cos(x), cos(x)));
        assert(nearly(sym_tan(x), tan(x)));
        assert(nearly(sym_exp(x), exp(x)));
        assert(nearly(sym_floor(x), floor(x)));
        assert(nearly(sym_ceil(x), ceil(x)));
        assert(nearly(sym_round(x), round(x)));
        assert(nearly(sym_abs(x - 1.0), fabs(x - 1.0)));
        if (x > 0){
            assert(nearly(sym_log(x), log(x)));
            assert(nearly(sym_log10(x), log10(x)));
            assert(nearly(sym_log2(x), log2(x)));
            assert(nearly(sym_sqrt(x), sqrt(x)));
        }
        if (fabs(x) <= 1.0){
            assert(nearly(sym_asin(x), asin(x)));
            assert(nearly(sym_acos(x), acos(x)));
        }
        assert(nearly(sym_atan(x), atan(x)));
    }
    assert(nearly(sym_pow(2.0, 10.0), 1024.0));
    assert(nearly(sym_pow(9.0, 0.5), 3.0));
    assert(sym_runtime_abi_version == SYM_RUNTIME_ABI_VERSION);
    assert(SYM_RUNTIME_ABI_VERSION == 1);
}
static void test_boundaries(void){
    assert(sym_sin(0.0) == 0.0 && !signbit(sym_sin(-0.0)) == 0);
    assert(signbit(sym_sin(-0.0)));
    assert(sym_cos(0.0) == 1.0);
    assert(sym_abs(-0.0) == 0.0 && !signbit(sym_abs(-0.0)));
    assert(sym_floor(2.5) == 2.0);
    assert(sym_floor(-2.5) == -3.0);
    assert(sym_ceil(2.1) == 3.0);
    assert(sym_ceil(-2.1) == -2.0);
    assert(sym_round(2.5) == 3.0);
    assert(sym_round(-2.5) == -3.0);
    assert(sym_round(2.4) == 2.0);
    assert(sym_sqrt(0.0) == 0.0);
    assert(sym_pow(0.0, 0.0) == 1.0);
    assert(sym_pow(5.0, 0.0) == 1.0);
    assert(isnan(sym_sqrt(-1.0)));
    assert(isnan(sym_log(-1.0)));
    assert(isnan(sym_asin(2.0)));
    assert(isnan(sym_acos(-2.0)));
    assert(isnan(sym_pow(-1.0, 0.5)));
    assert(isinf(sym_exp(1000.0)));
    assert(isnan(sym_sin(INFINITY)));
    assert(isnan(sym_cos(NAN)));
    assert(sym_log(0.0) == -INFINITY);
    assert(nearly(sym_exp(1.0), 2.718281828459045));
    assert(nearly(sym_log(2.718281828459045), 1.0));
    assert(nearly(sym_sqrt(2.0), 1.4142135623730951));
}
static double eval_ok(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Environment env;
    environment_init(&env);
    double result = 0.0;
    assert(eval_expression(expr, &env, &result) == EVAL_OK);
    environment_free(&env);
    expr_free(expr);
    return result;
}
static void test_interpreter_comparison(void){
    assert(nearly(eval_ok("sin(1)"), sym_sin(1.0)));
    assert(nearly(eval_ok("cos(1)"), sym_cos(1.0)));
    assert(nearly(eval_ok("sqrt(2)"), sym_sqrt(2.0)));
    assert(nearly(eval_ok("pow(2, 10)"), sym_pow(2.0, 10.0)));
    assert(nearly(eval_ok("floor(2.7)"), sym_floor(2.7)));
    assert(nearly(eval_ok("abs(0 - 3)"), sym_abs(-3.0)));
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "sqrt(0 - 1)");
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Environment env;
    environment_init(&env);
    double result = 0.0;
    assert(eval_expression(expr, &env, &result) == EVAL_MATH_ERROR);
    assert(isnan(sym_sqrt(-1.0)));
    environment_free(&env);
    expr_free(expr);
}
static void test_runtime_io(void){
    assert(sym_print(42.0) == 42.0);
    FILE *file = tmpfile();
    assert(file != NULL);
    fputs("41\n", file);
    rewind(file);
    /* dup the temp file onto stdin for sym_input */
    int saved = dup(0);
    assert(saved >= 0);
    assert(dup2(fileno(file), 0) >= 0);
    double value = sym_input();
    assert(dup2(saved, 0) >= 0);
    close(saved);
    fclose(file);
    assert(value == 41.0);
}
static void test_alloc_free(void){
    assert(sym_alloc(0) == NULL);
    unsigned char *p = sym_alloc(16);
    assert(p != NULL);
    p[0] = 65;
    p[15] = 66;
    assert(p[0] == 65 && p[15] == 66);
    sym_free(p);
    sym_free(NULL);
}
int main(void){
    test_wrappers_match_libm();
    test_alloc_free();
    test_boundaries();
    test_interpreter_comparison();
    test_runtime_io();
    puts("sym runtime tests passed");
    return 0;
}
