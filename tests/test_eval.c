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
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "let y = 5", &result) == EVAL_OK);
    assert(run(&env, "x + y", &result) == EVAL_OK);
    assert(result == 15);
    assert(run(&env, "let z = x ^ 2 + y", &result) == EVAL_OK);
    assert(run(&env, "z", &result) == EVAL_OK);
    assert(result == 105);
    assert(run(&env, "let x = 20", &result) == EVAL_OK);
    assert(run(&env, "x + y", &result) == EVAL_OK);
    assert(result == 25);
    assert(run(&env, "unknown + 1", &result) == EVAL_UNDEFINED_SYMBOL);
    environment_free(&env);
    puts("evaluator passed");
    return 0;
}
