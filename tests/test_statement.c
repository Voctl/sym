#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "parser.h"
static Stmt *parse(const char *source, Parser *parser, Lexer *lexer){
    lexer_init(lexer, source);
    parser_init(parser, lexer);
    Stmt *stmt = parser_parse_statement(parser);
    assert(stmt != NULL);
    assert(parser->current.kind == TOKEN_EOF);
    return stmt;
}
static void test_let_statement(void){
    Lexer lexer;
    Parser parser;
    Stmt *stmt = parse("let x = 10", &parser, &lexer);
    assert(stmt->kind == STMT_LET);
    assert(strcmp(stmt->as.let.name, "x") == 0);
    assert(stmt->as.let.initializer->kind == EXPR_NUMBER);
    assert(strcmp(stmt->as.let.initializer->as.number.lexeme, "10") == 0);
    stmt_free(stmt);
}
static void test_expression_statement(void){
    Lexer lexer;
    Parser parser;
    Stmt *stmt = parse("x + 5", &parser, &lexer);
    assert(stmt->kind == STMT_EXPRESSION);
    assert(stmt->as.expression->kind == EXPR_BINARY);
    assert(stmt->as.expression->as.binary.op == BINARY_ADD);
    stmt_free(stmt);
}
int main(void){
    test_let_statement();
    test_expression_statement();
    puts("statement parser passed");
    return 0;
}
