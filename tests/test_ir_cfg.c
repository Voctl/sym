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
static void test_while_cfg_and_loop(void){
    IrModule *module = lower_ok("{ let i = 0; while (i < 3) { i = i + 1 } }");
    IrCfg *cfg = build_ok(module);
    const IrCfgFunction *fn = cfg_fn(cfg, 0);
    assert(fn->loop_count == 1);
    assert(fn->loop_count == 1 && fn->loops[0].block_count >= 2);
    int has_back_edge_header = 0;
    for (size_t i = 0; i < fn->block_count; i++){
        for (size_t s = 0; s < fn->blocks[i].successor_count; s++){
            if (fn->blocks[i].successor_ids[s] == fn->loops[0].header_block)
                has_back_edge_header = 1;
        }
    }
    assert(has_back_edge_header);
    ir_cfg_free(cfg);
    ir_module_free(module);
}
static void test_nested_loops_and_dominators(void){
    IrModule *module = lower_ok("{ let i = 0; while (i < 3) { let j = 0; while (j < 3) { j = j + 1 } i = i + 1 } }");
    IrCfg *cfg = build_ok(module);
    const IrCfgFunction *fn = cfg_fn(cfg, 0);
    assert(fn->loop_count == 2);
    assert(fn->blocks[0].immediate_dominator == -1);
    int checked = 0;
    for (size_t i = 1; i < fn->block_count; i++){
        if (fn->blocks[i].reachable){
            assert(fn->blocks[i].immediate_dominator >= 0);
            checked++;
        }
    }
    assert(checked > 0);
    ir_cfg_free(cfg);
    ir_module_free(module);
}
static void test_unreachable_blocks(void){
    IrModule *module = lower_ok("fn f() { return 1; { 2 } }");
    IrCfg *cfg = build_ok(module);
    const IrCfgFunction *fn = cfg_fn(cfg, 1);
    int has_unreachable = 0;
    for (size_t i = 0; i < fn->block_count; i++){
        if (!fn->blocks[i].reachable)
            has_unreachable = 1;
    }
    assert(has_unreachable);
    assert(ir_cfg_is_reachable(cfg, 1, 0) == 1);
    ir_cfg_free(cfg);
    ir_module_free(module);
}
static void test_malformed_cfg_rejected(void){
    IrCfg *cfg = (IrCfg *)1;
    assert(ir_cfg_build(NULL, &cfg) == IR_CFG_INVALID_MODULE);
    assert(cfg == NULL);
    IrModule *module = lower_ok("if (true) { 1 } else { 2 }");
    IrFunction *main_fn = &module->functions[0];
    int first_label = -1;
    for (size_t i = 0; i < main_fn->instruction_count; i++){
        if (main_fn->instructions[i].op == IR_LABEL){
            if (first_label < 0)
                first_label = main_fn->instructions[i].label;
            else
                main_fn->instructions[i].label = first_label;
        }
    }
    assert(first_label >= 0);
    assert(ir_cfg_build(module, &cfg) == IR_CFG_INVALID_IR);
    assert(cfg == NULL);
    ir_module_free(module);
}
static void test_cfg_input_unchanged(void){
    IrModule *module = lower_ok("{ let i = 0; while (i < 3) { i = i + 1 } i }");
    char before[8192];
    FILE *file = tmpfile();
    assert(file != NULL);
    ir_print(file, module);
    rewind(file);
    size_t length = fread(before, 1, sizeof(before) - 1, file);
    before[length] = '\0';
    fclose(file);
    IrCfg *a = build_ok(module);
    IrCfg *b = build_ok(module);
    assert(a->functions[0].block_count == b->functions[0].block_count);
    ir_cfg_free(a);
    ir_cfg_free(b);
    char after[8192];
    file = tmpfile();
    assert(file != NULL);
    ir_print(file, module);
    rewind(file);
    length = fread(after, 1, sizeof(after) - 1, file);
    after[length] = '\0';
    fclose(file);
    assert(strcmp(before, after) == 0);
    ir_module_free(module);
}
int main(void){
    test_straight_line();
    test_if_else_cfg();
    test_while_cfg_and_loop();
    test_nested_loops_and_dominators();
    test_unreachable_blocks();
    test_malformed_cfg_rejected();
    test_cfg_input_unchanged();
    puts("ir cfg tests passed");
    return 0;
}
