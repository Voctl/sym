#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "ir.h"
#include "ir_lower.h"
#include "mir.h"
#include "mir_lower.h"
#include "mir_validate.h"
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
static MirModule *lower_mir_ok(const char *source, IrModule **module_out){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    MirModule *mir = NULL;
    assert(mir_lower(module, &mir) == MIR_LOWER_OK);
    assert(mir != NULL);
    assert(mir_validate(mir) == MIR_VALID_OK);
    if (module_out)
        *module_out = module;
    else
        ir_module_free(module);
    return mir;
}
static MirModule *lower_mir(const char *source){
    return lower_mir_ok(source, NULL);
}
static const MirFunction *find_function(const MirModule *module, const char *name){
    for (size_t f = 0; f < module->function_count; f++){
        if (module->functions[f].name && strcmp(module->functions[f].name, name) == 0)
            return &module->functions[f];
    }
    return NULL;
}
static size_t count_op(const MirModule *module, MirOp op){
    size_t count = 0;
    for (size_t f = 0; f < module->function_count; f++){
        for (size_t b = 0; b < module->functions[f].block_count; b++){
            for (size_t i = 0; i < module->functions[f].blocks[b].instruction_count; i++){
                if (module->functions[f].blocks[b].instructions[i].op == op)
                    count++;
            }
        }
    }
    return count;
}
static int function_terminated(const MirFunction *function){
    for (size_t b = 0; b < function->block_count; b++){
        const MirBasicBlock *block = &function->blocks[b];
        if (!block->instruction_count)
            return 0;
        MirOp op = block->instructions[block->instruction_count - 1].op;
        if (op != MIR_JUMP && op != MIR_BRANCH && op != MIR_RETURN)
            return 0;
    }
    return function->block_count > 0;
}
static void test_arithmetic_and_variables(void){
    MirModule *mir = lower_mir("{ let x = 10; let y = 20; let z = x + y * 2; z }");
    const MirFunction *main_fn = find_function(mir, "main");
    assert(main_fn != NULL && main_fn->id == 0);
    assert(function_terminated(main_fn));
    assert(count_op(mir, MIR_CONST_FLOAT) >= 3);
    assert(count_op(mir, MIR_ADD) == 1);
    assert(count_op(mir, MIR_MUL) == 1);
    assert(count_op(mir, MIR_LOAD) >= 3);
    assert(count_op(mir, MIR_STORE) >= 3);
    assert(count_op(mir, MIR_RETURN) == 1);
    assert(main_fn->slots != NULL && main_fn->slot_count == 3);
    for (size_t i = 0; i < main_fn->slot_count; i++)
        assert(main_fn->slots[i].kind == MIR_VALUE_FLOAT);
    mir_module_free(mir);
}
static void test_shadowing_slots(void){
    IrModule *module = NULL;
    MirModule *mir = lower_mir_ok("{ let x = 1; { let x = 2 }; x }", &module);
    const MirFunction *main_fn = find_function(mir, "main");
    assert(main_fn->slot_count == 2);
    assert(main_fn->slots[0].variable_id != main_fn->slots[1].variable_id);
    assert(strcmp(main_fn->slots[0].name, "x") == 0);
    assert(strcmp(main_fn->slots[1].name, "x") == 0);
    mir_module_free(mir);
    ir_module_free(module);
}
int main(void){
    test_arithmetic_and_variables();
    test_shadowing_slots();
    puts("mir tests passed");
    return 0;
}
