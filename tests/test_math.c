#include <assert.h>
#include <stdio.h>
#include <math.h>
#include "parser.h"
#include "eval.h"
#include "environment.h"
static EvalStatus run(Environment *env, const char *source, double *result){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    assert(stmt != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    EvalStatus status = eval_statement(stmt, env, result);
    stmt_free(stmt);
    return status;
}
int main(void){
    Environment env;
    double result;
    environment_init(&env);
    assert(run(&env, "sqrt(25)", &result) == EVAL_OK);
    assert(result == 5.0);
    assert(run(&env, "sin(0)", &result) == EVAL_OK);
    assert(result == 0.0);
    assert(run(&env, "cos(0)", &result) == EVAL_OK);
    assert(result == 1.0);
    assert(run(&env, "abs(-15)", &result) == EVAL_OK);
    assert(result == 15.0);
    assert(run(&env, "log(1)", &result) == EVAL_OK);
    assert(result == 0.0);
    assert(run(&env, "pow(2, 8)", &result) == EVAL_OK);
    assert(result == 256.0);
    assert(run(&env, "sqrt(-1)", &result) == EVAL_MATH_ERROR);
    assert(run(&env, "pow(2)", &result) == EVAL_ARGUMENT_COUNT);
    assert(run(&env, "unknown(1)", &result) == EVAL_UNKNOWN_FUNCTION);
    environment_free(&env);
    puts("math functions passed");
    return 0;
}
