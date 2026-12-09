#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "ir.h"
#include "ir_lower.h"
#include "ir_validate.h"
#include "ir_cfg.h"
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
static IrModule *lower_ok(const char *source){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    return module;
}
static IrCfg *build_ok(const IrModule *module){
    IrCfg *cfg = NULL;
    assert(ir_cfg_build(module, &cfg) == IR_CFG_OK);
    assert(cfg != NULL);
    return cfg;
}
static const IrCfgFunction *cfg_fn(const IrCfg *cfg, int function_id){
    const IrCfgFunction *function = ir_cfg_find_function(cfg, function_id);
    assert(function != NULL);
    return function;
}
static void test_straight_line(void){
    IrModule *module = lower_ok("42");
    IrCfg *cfg = build_ok(module);
    const IrCfgFunction *fn = cfg_fn(cfg, 0);
    assert(fn->entry_block == 0);
    assert(fn->block_count == 1);
    assert(fn->blocks[0].reachable == 1);
    assert(fn->blocks[0].has_return == 1);
    assert(fn->loops == NULL || fn->loop_count == 0);
    ir_cfg_free(cfg);
    ir_module_free(module);
}
static void test_if_else_cfg(void){
    IrModule *module = lower_ok("if (true) { 1 } else { 2 }");
    IrCfg *cfg = build_ok(module);
    const IrCfgFunction *fn = cfg_fn(cfg, 0);
    assert(fn->block_count == 5);
    assert(fn->blocks[0].successor_count == 2);
    assert(fn->blocks[4].predecessor_count == 2);
    assert(fn->blocks[4].has_return == 1);
    assert(ir_cfg_is_reachable(cfg, 0, 4) == 1);
    ir_cfg_free(cfg);
    ir_module_free(module);
}
int main(void){
    test_straight_line();
    test_if_else_cfg();
    puts("ir cfg tests passed");
    return 0;
}
