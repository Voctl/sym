#include <assert.h>
#include <stdio.h>
#include "parser.h"
#include "eval.h"
#include "environment.h"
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
static void test_single_argument(Environment *env, double *result){
    assert(run(env, "fn square(x) = x ^ 2", result) == EVAL_OK);
    assert(run(env, "square(5)", result) == EVAL_OK);
    assert(*result == 25);
}
static void test_multiple_arguments(Environment *env, double *result){
    assert(run(env, "fn add(a, b) = a + b", result) == EVAL_OK);
    assert(run(env, "add(10, 20)", result) == EVAL_OK);
    assert(*result == 30);
}
static void test_nested_functions(Environment *env, double *result){
    assert(run(env, "fn twice(x) = square(x) * 2", result) == EVAL_OK);
    assert(run(env, "twice(5)", result) == EVAL_OK);
    assert(*result == 50);
}
static void test_zero_arguments(Environment *env, double *result){
    assert(run(env, "fn answer() = 42", result) == EVAL_OK);
    assert(run(env, "answer()", result) == EVAL_OK);
    assert(*result == 42);
}
static void test_local_scope(Environment *env, double *result){
    assert(run(env, "let x = 100", result) == EVAL_OK);
    assert(run(env, "fn identity(x) = x", result) == EVAL_OK);
    assert(run(env, "identity(5)", result) == EVAL_OK);
    assert(*result == 5);
    assert(run(env, "x", result) == EVAL_OK);
    assert(*result == 100);
}
static void test_redefinition(Environment *env, double *result){
    assert(run(env, "fn square(x) = x * 3", result) == EVAL_OK);
    assert(run(env, "square(4)", result) == EVAL_OK);
    assert(*result == 12);
}
static void test_errors(Environment *env, double *result){
    assert(run(env, "square()", result) == EVAL_ARGUMENT_COUNT);
    assert(run(env, "unknown(1)", result) == EVAL_UNKNOWN_FUNCTION);
}
static void test_recursion_limit(Environment *env, double *result){
    assert(run(env, "fn loop(x) = loop(x)", result) == EVAL_OK);
    assert(run(env, "loop(1)", result) == EVAL_RECURSION_LIMIT);
}
int main(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    test_single_argument(&env, &result);
    test_multiple_arguments(&env, &result);
    test_nested_functions(&env, &result);
    test_zero_arguments(&env, &result);
    test_local_scope(&env, &result);
    test_redefinition(&env, &result);
    test_errors(&env, &result);
    test_recursion_limit(&env, &result);
    environment_free(&env);
    puts("user functions passed");
    return 0;
}
