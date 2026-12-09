#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "semantic.h"
#include "ir.h"
#include "ir_lower.h"
#include "ir_validate.h"
#include "ir_interpreter.h"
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
static void test_expression_locations(void){
    Expr *expr = parse_expr("x + y");
    assert(expr->line == 1 && expr->column == 3);
    assert(expr->as.binary.left->line == 1 && expr->as.binary.left->column == 1);
    assert(expr->as.binary.right->column == 5);
    expr_free(expr);
    expr = parse_expr("\n  x +\n  y");
    assert(expr->line == 2);
    assert(expr->as.binary.right->line == 3);
    expr_free(expr);
}
static void test_statement_locations(void){
    Stmt *stmt = parse_stmt("{ let x = 1\nx + 1 }");
    assert(stmt->kind == STMT_BLOCK);
    assert(stmt->line == 1 && stmt->column == 1);
    assert(stmt->as.block.statements[0]->line == 1);
    assert(stmt->as.block.statements[1]->line == 2);
    stmt_free(stmt);
}
static void test_parser_error_location(void){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, "if true { 1 }");
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    assert(stmt == NULL);
    assert(parser.error_message != NULL);
    assert(parser.error_line == 1 && parser.error_column == 4);
}
static void test_semantic_undefined_variable_diag(void){
    Stmt *stmt = parse_stmt("{ let x = 1\nx + missing }");
    SemanticDiagnostic diag;
    assert(semantic_analyze_in_diag(stmt, NULL, &diag) == SEMANTIC_UNDEFINED_VARIABLE);
    assert(diag.status == SEMANTIC_UNDEFINED_VARIABLE);
    assert(diag.line == 2);
    assert(diag.expression != NULL && diag.expression->kind == EXPR_SYMBOL);
    assert(strcmp(diag.expression->as.symbol.name, "missing") == 0);
    assert(diag.function_name == NULL);
    stmt_free(stmt);
}
static void test_semantic_diag_function_context(void){
    Stmt *stmt = parse_stmt("fn compute() { return missing }");
    SemanticDiagnostic diag;
    assert(semantic_analyze_in_diag(stmt, NULL, &diag) == SEMANTIC_UNDEFINED_VARIABLE);
    assert(diag.function_name != NULL && strcmp(diag.function_name, "compute") == 0);
    stmt_free(stmt);
}
int main(void){
    test_expression_locations();
    test_statement_locations();
    test_parser_error_location();
    test_semantic_undefined_variable_diag();
    test_semantic_diag_function_context();
    puts("diagnostic tests passed");
    return 0;
}
