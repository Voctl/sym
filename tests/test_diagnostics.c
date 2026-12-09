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
static void test_ir_instruction_locations(void){
    Stmt *stmt = parse_stmt("{ let x = 1\nx + 1 }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    const IrFunction *main_fn = &module->functions[0];
    int found_load = 0;
    for (size_t i = 0; i < main_fn->instruction_count; i++){
        if (main_fn->instructions[i].op == IR_LOAD && main_fn->instructions[i].line == 2)
            found_load = 1;
    }
    assert(found_load);
    ir_module_free(module);
}
static void test_lower_diagnostic_location(void){
    Stmt *stmt = parse_stmt("missing + 1");
    IrModule *module = (IrModule *)1;
    IrLowerDiagnostic diag;
    assert(ir_lower_statement_diag(stmt, &module, &diag) == IR_LOWER_INVALID_AST);
    assert(module == NULL);
    assert(diag.status == IR_LOWER_INVALID_AST);
    assert(diag.line == 1 && diag.column == 1);
    stmt_free(stmt);
}
static void test_validator_diagnostic_location(void){
    IrModule *module = NULL;
    Stmt *stmt = parse_stmt("42");
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    module->functions[0].instructions[1].destination = -1;
    IrValidateDiagnostic diag;
    assert(ir_validate_diag(module, &diag) == IR_VALID_INVALID_INSTRUCTION);
    assert(diag.function_index == 0);
    assert(diag.instruction_index == 1);
    assert(diag.line == 1);
    ir_module_free(module);
}
static void test_interpreter_diagnostic_location(void){
    Stmt *stmt = parse_stmt("1 / 0");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    IrInterpreterDiagnostic diag;
    assert(ir_interpret_diag(module, &result, &diag) == IR_INTERPRETER_RUNTIME_ERROR);
    assert(diag.function_index == 0);
    assert(diag.line == 1);
    const IrFunction *main_fn = &module->functions[0];
    assert(main_fn->instructions[diag.instruction_index].op == IR_BINARY);
    assert(main_fn->instructions[diag.instruction_index].binary_op == BINARY_DIV);
    ir_module_free(module);
}
int main(void){
    test_expression_locations();
    test_statement_locations();
    test_parser_error_location();
    test_semantic_undefined_variable_diag();
    test_semantic_diag_function_context();
    test_ir_instruction_locations();
    test_lower_diagnostic_location();
    test_validator_diagnostic_location();
    test_interpreter_diagnostic_location();
    puts("diagnostic tests passed");
    return 0;
}
