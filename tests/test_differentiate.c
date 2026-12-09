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
int main(void){
    test_invalid_arguments();
    puts("differentiation passed");
    return 0;
}
