#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "eval.h"
#include "environment.h"
#include "semantic.h"
#include "tokenizer.h"
#include "differentiate.h"
#include "simplify.h"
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
static void check_semantic(const char *source, SemanticStatus expected){
    Stmt *stmt = parse_stmt(source);
    assert(semantic_analyze(stmt) == expected);
    stmt_free(stmt);
}
static void test_valid_and_undefined_variables(void){
    check_semantic("42", SEMANTIC_OK);
    check_semantic("{ let x = 10; x + 1 }", SEMANTIC_OK);
    check_semantic("let x = unknown_variable", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("unknown_variable", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_analyze_in_environment(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    Stmt *stmt = parse_stmt("x + 1");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    stmt_free(stmt);
    environment_free(&env);
}
static void test_function_references(void){
    check_semantic("unknown_function(10)", SEMANTIC_UNDEFINED_FUNCTION);
    check_semantic("sin(0)", SEMANTIC_OK);
    check_semantic("cos(0) + tan(0) + sqrt(4)", SEMANTIC_OK);
    check_semantic("log(1) + log10(10) + exp(0)", SEMANTIC_OK);
    check_semantic("pow(2, 3)", SEMANTIC_OK);
    check_semantic("asin(0)", SEMANTIC_OK);
}
static void test_nested_scopes_and_shadowing(void){
    check_semantic("{ let x = 1; { let y = 2; x + y } }", SEMANTIC_OK);
    check_semantic("{ let x = 1; { let x = 2; x } }", SEMANTIC_OK);
    check_semantic("{ let x = 1; { let y = x; y } }", SEMANTIC_OK);
    check_semantic("{ { let y = 2 }; y }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_declaration_order(void){
    check_semantic("{ let x = x }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let x = 10; { let x = x + 1; x } }", SEMANTIC_OK);
    check_semantic("{ x; let x = 1 }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_assignment_resolution(void){
    check_semantic("{ let x = 1; x = 2 }", SEMANTIC_OK);
    check_semantic("{ let x = 1; { x = 2 } }", SEMANTIC_OK);
    check_semantic("unknown = 10", SEMANTIC_INVALID_ASSIGNMENT);
    check_semantic("{ let x = 1; { let y = 2; z = 3 } }", SEMANTIC_INVALID_ASSIGNMENT);
    check_semantic("{ let x = 1; x = unknown_variable }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_return_validation(void){
    check_semantic("return 42", SEMANTIC_INVALID_RETURN);
    check_semantic("{ return 42 }", SEMANTIC_INVALID_RETURN);
    check_semantic("if (true) { return 1 }", SEMANTIC_INVALID_RETURN);
    check_semantic("fn f() { return 42 }", SEMANTIC_OK);
    check_semantic("fn f() { { { return 42 } } }", SEMANTIC_OK);
    check_semantic("fn f(x) { if (x) { return 1 } return 0 }", SEMANTIC_OK);
}
static void test_function_parameters(void){
    check_semantic("fn f(x, y) { return x + y }", SEMANTIC_OK);
    check_semantic("fn f(x) = x + missing", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("fn f(x) { return y }", SEMANTIC_UNDEFINED_VARIABLE);
    char **params = calloc(2, sizeof(*params));
    assert(params != NULL);
    params[0] = malloc(2);
    params[1] = malloc(2);
    assert(params[0] != NULL && params[1] != NULL);
    memcpy(params[0], "x", 2);
    memcpy(params[1], "x", 2);
    assert(params[0] != NULL && params[1] != NULL);
    Stmt *stmt = stmt_function("f", 1, params, 2, stmt_expression(expr_symbol("x", 1)));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_DUPLICATE_PARAMETER);
    stmt_free(stmt);
}
static void test_recursive_and_nested_functions(void){
    check_semantic("fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) }", SEMANTIC_OK);
    check_semantic("fn f(x) = f(x)", SEMANTIC_OK);
    check_semantic("{ fn outer() { fn inner(x) { return x } return inner(1) } outer() }", SEMANTIC_OK);
    check_semantic("fn f() { return g() }", SEMANTIC_UNDEFINED_FUNCTION);
}
static void test_closures(void){
    check_semantic("{ let base = 100; fn addbase(x) { return x + base } addbase(1) }", SEMANTIC_OK);
    check_semantic("fn outer() { let y = 5; fn inner() { return y } return inner() }", SEMANTIC_OK);
    check_semantic("{ fn f() { return missing } f() }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_mutual_recursion(void){
    check_semantic("{ fn even(n) { if (n == 0) { return true } return odd(n - 1) } fn odd(n) { if (n == 0) { return false } return even(n - 1) } even(10) }", SEMANTIC_OK);
}
static void test_if_and_while_analysis(void){
    check_semantic("{ let x = 1; if (x > 0) { x } else { x } }", SEMANTIC_OK);
    check_semantic("if (missing) { 1 }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("if (true) { missing }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let i = 0; while (i < 3) { i = i + 1 } }", SEMANTIC_OK);
    check_semantic("while (missing) { 1 }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let i = 0; while (i < 3) { let t = i; i = i + 1 } }", SEMANTIC_OK);
}
static void test_incremental_environment(void){
    Environment env;
    double result = 0;
    size_t before;
    environment_init(&env);
    assert(run(&env, "let x = 10", &result) == EVAL_OK);
    assert(run(&env, "fn addone(v) { return v + x }", &result) == EVAL_OK);
    Stmt *stmt = parse_stmt("addone(x)");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    stmt_free(stmt);
    before = env.count;
    stmt = parse_stmt("let y = x + 1");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    assert(env.count == before);
    stmt_free(stmt);
    stmt = parse_stmt("y");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_UNDEFINED_VARIABLE);
    stmt_free(stmt);
    environment_free(&env);
}
static void test_null_and_invalid_nodes(void){
    assert(semantic_analyze(NULL) == SEMANTIC_INVALID_EXPRESSION);
    assert(semantic_analyze_in(NULL, NULL) == SEMANTIC_INVALID_EXPRESSION);
    Stmt *bad = stmt_block(NULL, 0);
    assert(bad != NULL);
    bad->as.block.statement_count = 1;
    assert(semantic_analyze(bad) == SEMANTIC_INVALID_EXPRESSION);
    bad->as.block.statement_count = 0;
    stmt_free(bad);
    Stmt *ret = stmt_return(NULL);
    assert(ret != NULL);
    assert(semantic_analyze(ret) == SEMANTIC_INVALID_RETURN);
    stmt_free(ret);
}
static void test_status_strings(void){
    assert(strcmp(semantic_status_string(SEMANTIC_OK), "ok") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_UNDEFINED_VARIABLE), "undefined variable") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_UNDEFINED_FUNCTION), "undefined function") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_DUPLICATE_PARAMETER), "duplicate parameter") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_INVALID_RETURN), "return outside function") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_INVALID_ASSIGNMENT), "invalid assignment") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_INVALID_EXPRESSION), "invalid expression") == 0);
    assert(strcmp(semantic_status_string(SEMANTIC_OUT_OF_MEMORY), "out of memory") == 0);
    assert(semantic_status_string((SemanticStatus)999) != NULL);
}
static void test_valid_program_analyzes_and_evaluates(void){
    Stmt *stmt = parse_stmt("{ let total = 0; let i = 1; while (i <= 4) { if (i == 2) { total = total + 10 } else { total = total + i } i = i + 1 } total }");
    assert(semantic_analyze(stmt) == SEMANTIC_OK);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_OK && result == 18);
    environment_free(&env);
    stmt_free(stmt);
}
static void test_repeated_analysis(void){
    Stmt *stmt = parse_stmt("{ let x = 2; fn f(v) { return v * x } f(21) }");
    for (int i = 0; i < 50; i++)
        assert(semantic_analyze(stmt) == SEMANTIC_OK);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_OK && result == 42);
    environment_free(&env);
    stmt_free(stmt);
}
static void test_short_circuit_still_checked_statically(void){
    check_semantic("false && missing", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("true || missing_function(1)", SEMANTIC_UNDEFINED_FUNCTION);
    check_semantic("{ let x = 1; x > 0 || missing }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_builtin_arity_left_to_evaluator(void){
    check_semantic("sin()", SEMANTIC_INVALID_EXPRESSION);
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "sin()", &result) == EVAL_ARGUMENT_COUNT);
    environment_free(&env);
}
static void test_user_function_from_environment(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    assert(run(&env, "fn triple(x) { return x * 3 }", &result) == EVAL_OK);
    Stmt *stmt = parse_stmt("triple(2)");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    stmt_free(stmt);
    stmt = parse_stmt("quadruple(2)");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_UNDEFINED_FUNCTION);
    stmt_free(stmt);
    environment_free(&env);
}
static void test_return_nesting_validation(void){
    check_semantic("while (true) { return 1 }", SEMANTIC_INVALID_RETURN);
    check_semantic("fn f() { while (true) { if (true) { return 1 } } }", SEMANTIC_OK);
    check_semantic("fn f() { return }", SEMANTIC_OK);
}
static void test_assignment_in_functions(void){
    check_semantic("fn f(x) { x = x + 1; return x }", SEMANTIC_OK);
    check_semantic("{ let y = 1; fn f() { y = 2 } }", SEMANTIC_OK);
    check_semantic("fn f() { missing = 2 }", SEMANTIC_INVALID_ASSIGNMENT);
}
static void test_call_arguments_checked(void){
    check_semantic("sin(missing)", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let x = 1; pow(x, missing) }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let x = 1; sin(x) + cos(x) }", SEMANTIC_OK);
}
static void test_invalid_function_headers(void){
    Stmt *stmt = stmt_function("", 0, NULL, 0, stmt_expression(expr_number("1", 1)));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_EXPRESSION);
    stmt_free(stmt);
    char **params = calloc(1, sizeof(*params));
    assert(params != NULL);
    params[0] = malloc(1);
    assert(params[0] != NULL);
    params[0][0] = '\0';
    stmt = stmt_function("f", 1, params, 1, stmt_expression(expr_number("1", 1)));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_EXPRESSION);
    stmt_free(stmt);
}
static void test_eval_is_builtin_function(void){
    assert(eval_is_builtin_function("sin"));
    assert(eval_is_builtin_function("pow"));
    assert(eval_is_builtin_function("log10"));
    assert(!eval_is_builtin_function("missing"));
    assert(!eval_is_builtin_function(""));
    assert(!eval_is_builtin_function(NULL));
}
static void test_deep_nesting_analysis(void){
    char source[1024];
    strcpy(source, "{ let x = 1; ");
    for (int i = 0; i < 50; i++)
        strcat(source, "{ ");
    strcat(source, "x");
    for (int i = 0; i < 50; i++)
        strcat(source, " }");
    strcat(source, " }");
    check_semantic(source, SEMANTIC_OK);
}
static void test_boolean_expressions(void){
    check_semantic("{ let x = 1; x > 0 && x < 10 || false }", SEMANTIC_OK);
    check_semantic("{ let x = 1; !x && missing }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_analyze_in_parent_chain(void){
    Environment parent;
    Environment child;
    environment_init(&parent);
    assert(environment_set(&parent, "outer", 1));
    environment_init_scope(&child, &parent);
    assert(environment_set(&child, "inner", 2));
    Stmt *stmt = parse_stmt("outer + inner");
    assert(semantic_analyze_in(stmt, &child) == SEMANTIC_OK);
    stmt_free(stmt);
    stmt = parse_stmt("outer + missing");
    assert(semantic_analyze_in(stmt, &child) == SEMANTIC_UNDEFINED_VARIABLE);
    stmt_free(stmt);
    environment_free(&child);
    environment_free(&parent);
}
static void test_multiline_program(void){
    check_semantic("{\nfn f(n) {\nlet r = 1\nreturn r\n}\nf(3)\n}", SEMANTIC_OK);
    check_semantic("{\nlet x = 1\nwhile (x) {\nx = x - 1\n}\n}", SEMANTIC_OK);
}
static void test_repeated_parse_analyze_free(void){
    for (int i = 0; i < 100; i++){
        Stmt *stmt = parse_stmt("{ let x = 1; fn f(v) { return v + x } f(x) }");
        assert(semantic_analyze(stmt) == SEMANTIC_OK);
        stmt_free(stmt);
    }
}
static void test_block_function_forward_reference(void){
    check_semantic("{ fn a() { return b() } fn b() { return 1 } a() }", SEMANTIC_OK);
}
static void test_else_if_analysis(void){
    check_semantic("{ let x = 1; if (x > 2) { 1 } else if (x > 0) { 2 } else { 3 } }", SEMANTIC_OK);
    check_semantic("{ let x = 1; if (x > 2) { 1 } else if (missing) { 2 } }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_analysis_does_not_mutate_environment(void){
    Environment env;
    environment_init(&env);
    Stmt *stmt = parse_stmt("fn f(x) { let y = x; return y }");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    assert(env.count == 0);
    assert(env.function_count == 0);
    stmt_free(stmt);
    environment_free(&env);
}
static void test_symbolic_features_unaffected(void){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "x * x + 1");
    parser_init(&parser, &lexer);
    Expr *expr = parser_parse_expression(&parser);
    assert(expr != NULL);
    Expr *derivative = NULL;
    assert(expr_differentiate(expr, "x", &derivative) == DIFF_OK);
    Expr *simplified = expr_simplify(expr);
    assert(simplified != NULL);
    expr_free(expr);
    expr_free(derivative);
    expr_free(simplified);
}
static void test_loop_local_not_visible_after(void){
    check_semantic("{ let i = 0; while (i < 1) { let t = 5; i = i + 1 } t }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("{ let i = 0; while (i < 1) { let t = 5; i = t } }", SEMANTIC_OK);
}
static void test_forward_variable_in_function_body(void){
    check_semantic("{ fn f() { return y } let y = 5; f() }", SEMANTIC_UNDEFINED_VARIABLE);
}
static void test_invalid_assignment_name(void){
    Stmt *stmt = stmt_assign("", 0, expr_number("1", 1));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_EXPRESSION);
    stmt_free(stmt);
}
static void test_null_expression_operand(void){
    Stmt *stmt = stmt_expression(expr_unary(UNARY_NEGATIVE, NULL));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_EXPRESSION);
    stmt_free(stmt);
}
static void test_parameter_shadows_outer(void){
    check_semantic("{ let x = 1; fn f(x) { return x } f(2) }", SEMANTIC_OK);
    check_semantic("fn f(f) { return f }", SEMANTIC_OK);
}
static void test_combined_control_flow(void){
    check_semantic("fn f(n) { let i = 0; let acc = 0; while (i < n) { if (i == 3) { return acc } acc = acc + i; i = i + 1 } return acc }", SEMANTIC_OK);
}
static void test_dead_branch_still_checked(void){
    check_semantic("if (false) { missing } else { 1 }", SEMANTIC_UNDEFINED_VARIABLE);
    check_semantic("if (true) { 1 } else { missing_function() }", SEMANTIC_UNDEFINED_FUNCTION);
}
static void test_repl_sequence_definition_order(void){
    Environment env;
    double result = 0;
    environment_init(&env);
    Stmt *stmt = parse_stmt("later(1)");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_UNDEFINED_FUNCTION);
    stmt_free(stmt);
    assert(run(&env, "fn later(x) { return x }", &result) == EVAL_OK);
    stmt = parse_stmt("later(1)");
    assert(semantic_analyze_in(stmt, &env) == SEMANTIC_OK);
    stmt_free(stmt);
    environment_free(&env);
}
static void test_null_call_arguments(void){
    Stmt *stmt = stmt_expression(expr_call("sin", 3, NULL, 1));
    assert(stmt != NULL);
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_EXPRESSION);
    free(stmt->as.expression->as.call.name);
    free(stmt->as.expression);
    free(stmt);
}
static void test_all_builtin_names(void){
    const char *names[] = {
        "sin", "cos", "tan", "asin", "acos", "atan", "sqrt", "abs",
        "log", "log10", "log2", "exp", "floor", "ceil", "round", "pow"
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
        assert(eval_is_builtin_function(names[i]));
}
static void test_analyze_in_null_environment(void){
    Stmt *stmt = parse_stmt("{ let x = 1; x }");
    assert(semantic_analyze_in(stmt, NULL) == SEMANTIC_OK);
    stmt_free(stmt);
}
static void test_function_declaration_visibility(void){
    check_semantic("{ let r = f(); fn f() { return 1 } r }", SEMANTIC_OK);
    check_semantic("{ fn f() = 1; let a = f(); fn f() = 2; a + f() }", SEMANTIC_OK);
}
int main(void){
    test_valid_and_undefined_variables();
    test_analyze_in_environment();
    test_function_references();
    test_nested_scopes_and_shadowing();
    test_declaration_order();
    test_assignment_resolution();
    test_return_validation();
    test_function_parameters();
    test_recursive_and_nested_functions();
    test_closures();
    test_mutual_recursion();
    test_if_and_while_analysis();
    test_incremental_environment();
    test_null_and_invalid_nodes();
    test_status_strings();
    test_valid_program_analyzes_and_evaluates();
    test_repeated_analysis();
    test_short_circuit_still_checked_statically();
    test_builtin_arity_left_to_evaluator();
    test_user_function_from_environment();
    test_return_nesting_validation();
    test_assignment_in_functions();
    test_call_arguments_checked();
    test_invalid_function_headers();
    test_eval_is_builtin_function();
    test_deep_nesting_analysis();
    test_boolean_expressions();
    test_analyze_in_parent_chain();
    test_multiline_program();
    test_repeated_parse_analyze_free();
    test_block_function_forward_reference();
    test_else_if_analysis();
    test_analysis_does_not_mutate_environment();
    test_symbolic_features_unaffected();
    test_loop_local_not_visible_after();
    test_forward_variable_in_function_body();
    test_invalid_assignment_name();
    test_null_expression_operand();
    test_parameter_shadows_outer();
    test_combined_control_flow();
    test_dead_branch_still_checked();
    test_repl_sequence_definition_order();
    test_null_call_arguments();
    test_all_builtin_names();
    test_analyze_in_null_environment();
    test_function_declaration_visibility();
    puts("semantic tests passed");
    return 0;
}
