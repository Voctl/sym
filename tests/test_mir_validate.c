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
static MirModule *lower_mir(const char *source){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    MirModule *mir = NULL;
    assert(mir_lower(module, &mir) == MIR_LOWER_OK);
    ir_module_free(module);
    return mir;
}
static MirInstruction *find_instruction(MirModule *module, MirOp op){
    for (size_t f = 0; f < module->function_count; f++){
        for (size_t b = 0; b < module->functions[f].block_count; b++){
            for (size_t i = 0; i < module->functions[f].blocks[b].instruction_count; i++){
                if (module->functions[f].blocks[b].instructions[i].op == op)
                    return &module->functions[f].blocks[b].instructions[i];
            }
        }
    }
    return NULL;
}
static MirFunction *find_function_mut(MirModule *module, const char *name){
    for (size_t f = 0; f < module->function_count; f++){
        if (strcmp(module->functions[f].name, name) == 0)
            return &module->functions[f];
    }
    return NULL;
}
static void test_valid_and_null(void){
    assert(mir_validate(NULL) == MIR_VALID_INVALID_MODULE);
    MirModule *mir = lower_mir("{ fn f(x) { if (x > 0) { return x } return -x } f(3) }");
    assert(mir_validate(mir) == MIR_VALID_OK);
    mir_module_free(mir);
    mir = lower_mir("{ let c = 0; fn inc() { c = c + 1; return c } inc() }");
    assert(mir_validate(mir) == MIR_VALID_OK);
    mir_module_free(mir);
    assert(strcmp(mir_validate_status_string(MIR_VALID_UNDEFINED_REGISTER), "undefined register") == 0);
    assert(mir_validate_status_string((MirValidateStatus)999) != NULL);
}
static void test_undefined_register_slot_and_kind(void){
    MirModule *mir = lower_mir("{ let x = 40; x + 2 }");
    MirInstruction *instruction = find_instruction(mir, MIR_RETURN);
    assert(instruction != NULL);
    instruction->source1 = 9999;
    assert(mir_validate(mir) == MIR_VALID_UNDEFINED_REGISTER);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 40; x + 2 }");
    instruction = find_instruction(mir, MIR_LOAD);
    assert(instruction != NULL);
    instruction->slot_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_UNDEFINED_SLOT);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; let y = 2; x + y }");
    instruction = find_instruction(mir, MIR_CONST_FLOAT);
    assert(instruction != NULL);
    instruction->op = MIR_CONST_INT;
    instruction->int_value = 1;
    assert(mir_validate(mir) == MIR_VALID_INVALID_KIND);
    mir_module_free(mir);
}
static void test_block_structure(void){
    MirModule *mir = lower_mir("{ let x = 1; if (x > 0) { x = 2 } x }");
    MirInstruction *instruction = find_instruction(mir, MIR_JUMP);
    assert(instruction != NULL);
    instruction->label_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_UNDEFINED_LABEL);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; x + 1 }");
    MirFunction *main_fn = find_function_mut(mir, "main");
    assert(main_fn->blocks[0].instruction_count > 1);
    main_fn->blocks[0].instructions[0].op = MIR_RETURN;
    assert(mir_validate(mir) == MIR_VALID_INVALID_BLOCK);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; x + 1 }");
    main_fn = find_function_mut(mir, "main");
    main_fn->blocks[0].instructions[main_fn->blocks[0].instruction_count - 1].op = MIR_MOV;
    assert(mir_validate(mir) == MIR_VALID_INVALID_BLOCK);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; if (x > 0) { x = 2 } x }");
    main_fn = find_function_mut(mir, "main");
    int cleared = 0;
    for (size_t b = 0; b < main_fn->block_count && !cleared; b++){
        MirBasicBlock *block = &main_fn->blocks[b];
        if (block->instructions[block->instruction_count - 1].op == MIR_JUMP){
            block->successor_count = 0;
            cleared = 1;
        }
    }
    assert(cleared);
    assert(mir_validate(mir) == MIR_VALID_INVALID_BLOCK);
    mir_module_free(mir);
}
static void test_function_and_call_metadata(void){
    MirModule *mir = lower_mir("{ fn f(x) { return x } f(1) }");
    MirFunction *main_fn = find_function_mut(mir, "main");
    MirFunction *f_fn = find_function_mut(mir, "f");
    f_fn->id = main_fn->id;
    assert(mir_validate(mir) == MIR_VALID_INVALID_FUNCTION);
    mir_module_free(mir);
    mir = lower_mir("{ fn f(x, y) { return x + y } f(1, 2) }");
    f_fn = find_function_mut(mir, "f");
    assert(f_fn->parameter_count == 2);
    f_fn->parameters[1].vreg = f_fn->parameters[0].vreg;
    assert(mir_validate(mir) == MIR_VALID_INVALID_FUNCTION);
    mir_module_free(mir);
    mir = lower_mir("{ fn f(x) { return x } f(1) }");
    MirInstruction *call = find_instruction(mir, MIR_CALL);
    assert(call != NULL && call->argument_count == 1);
    call->argument_count = 0;
    assert(mir_validate(mir) == MIR_VALID_INVALID_CALL);
    mir_module_free(mir);
    mir = lower_mir("{ fn f(x) { return x } f(1) }");
    call = find_instruction(mir, MIR_CALL);
    assert(call != NULL);
    call->function_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_INVALID_CALL);
    mir_module_free(mir);
    mir = lower_mir("{ let x = pow(2, 3); x }");
    call = find_instruction(mir, MIR_CALL);
    assert(call != NULL && call->function_id == -1);
    call->argument_count = 1;
    assert(mir_validate(mir) == MIR_VALID_INVALID_CALL);
    mir_module_free(mir);
}
static void test_more_metadata_rejections(void){
    MirModule *mir = lower_mir("{ let x = 1; x + 1 }");
    MirInstruction *instruction = find_instruction(mir, MIR_CONST_FLOAT);
    assert(instruction != NULL);
    instruction->op = (MirOp)999;
    assert(mir_validate(mir) == MIR_VALID_INVALID_INSTRUCTION);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; x = x + 1; x }");
    instruction = find_instruction(mir, MIR_STORE);
    assert(instruction != NULL);
    instruction->slot_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_UNDEFINED_SLOT);
    mir_module_free(mir);
    mir = lower_mir("{ fn f(x) { return x } f(1) }");
    MirFunction *f_fn = find_function_mut(mir, "f");
    f_fn->parameters[0].variable_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_INVALID_FUNCTION);
    mir_module_free(mir);
    mir = lower_mir("{ let c = 0; fn inc() { c = c + 1; return c } inc() }");
    MirFunction *inc = find_function_mut(mir, "inc");
    assert(inc->capture_count == 1);
    inc->captures[0].function_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_INVALID_FUNCTION);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; let y = 2; x + y }");
    MirFunction *main_fn = find_function_mut(mir, "main");
    assert(main_fn->slot_count >= 2);
    main_fn->slots[1].variable_id = main_fn->slots[0].variable_id;
    assert(mir_validate(mir) == MIR_VALID_INVALID_FUNCTION);
    mir_module_free(mir);
    mir = lower_mir("{ let x = 1; if (x > 0) { x = 2 } x }");
    instruction = find_instruction(mir, MIR_BRANCH);
    assert(instruction != NULL);
    instruction->label_id = 9999;
    assert(mir_validate(mir) == MIR_VALID_UNDEFINED_LABEL);
    mir_module_free(mir);
}
int main(void){
    test_valid_and_null();
    test_undefined_register_slot_and_kind();
    test_block_structure();
    test_function_and_call_metadata();
    test_more_metadata_rejections();
    puts("mir validation tests passed");
    return 0;
}
