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
static char *dup_text(const char *text){
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    assert(copy != NULL);
    memcpy(copy, text, length + 1);
    return copy;
}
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
    assert(module != NULL);
    stmt_free(stmt);
    return module;
}
static IrModule *manual_module(size_t instruction_count){
    IrModule *module = ir_module_new();
    assert(module != NULL);
    module->functions = calloc(1, sizeof(*module->functions));
    assert(module->functions != NULL);
    module->function_count = 1;
    IrFunction *fn = &module->functions[0];
    fn->name = dup_text("main");
    fn->lexical_parent_id = -1;
    if (instruction_count){
        fn->instructions = calloc(instruction_count, sizeof(*fn->instructions));
        assert(fn->instructions != NULL);
    }
    fn->instruction_count = instruction_count;
    for (size_t i = 0; i < instruction_count; i++){
        fn->instructions[i].destination = -1;
        fn->instructions[i].source1 = -1;
        fn->instructions[i].source2 = -1;
        fn->instructions[i].label = -1;
    }
    return module;
}
static IrInstruction *at(IrModule *module, size_t index){
    return &module->functions[0].instructions[index];
}
static void init_result_slot(IrModule *module){
    IrInstruction *instruction = at(module, 0);
    instruction->op = IR_CONST;
    instruction->destination = 0;
    instruction->constant_value = 0.0;
}
static void test_valid_lowered_ir(void){
    IrModule *module = lower_ok("{ let x = 10; let y = 20; let z = x + y * 2; z }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_valid_manual_ir(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST;
    at(module, 1)->destination = 1;
    at(module, 1)->constant_value = 42.0;
    at(module, 2)->op = IR_RETURN;
    at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_null_module_and_status_strings(void){
    assert(ir_validate(NULL) == IR_VALID_INVALID_MODULE);
    assert(strcmp(ir_validate_status_string(IR_VALID_OK), "ok") == 0);
    assert(strcmp(ir_validate_status_string(IR_VALID_UNDEFINED_TEMPORARY), "undefined temporary") == 0);
    assert(strcmp(ir_validate_status_string(IR_VALID_DUPLICATE_LABEL), "duplicate label") == 0);
    assert(ir_validate_status_string((IrValidateStatus)999) != NULL);
}
static void test_invalid_function_metadata(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 0;
    free(module->functions[0].name);
    module->functions[0].name = NULL;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
    module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 0;
    module->functions[0].parameters = calloc(2, sizeof(char *));
    assert(module->functions[0].parameters != NULL);
    module->functions[0].parameters[0] = dup_text("x");
    module->functions[0].parameters[1] = dup_text("x");
    module->functions[0].parameter_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_duplicate_function_names(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 0;
    IrFunction *functions = calloc(2, sizeof(*functions));
    assert(functions != NULL);
    functions[0] = module->functions[0];
    functions[1] = module->functions[0];
    functions[1].name = dup_text("main");
    functions[1].instructions = calloc(2, sizeof(IrInstruction));
    assert(functions[1].instructions != NULL);
    functions[1].instructions[0].op = IR_CONST;
    functions[1].instructions[0].destination = 0;
    functions[1].instructions[1].op = IR_RETURN;
    free(module->functions);
    module->functions = functions;
    module->function_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_invalid_result_slot(void){
    IrModule *module = manual_module(2);
    at(module, 0)->op = IR_CONST;
    at(module, 0)->destination = 1;
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_RESULT_SLOT);
    ir_module_free(module);
    module = manual_module(2);
    init_result_slot(module);
    at(module, 0)->constant_value = 5.0;
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_RESULT_SLOT);
    ir_module_free(module);
    module = manual_module(0);
    assert(ir_validate(module) == IR_VALID_INVALID_RESULT_SLOT);
    ir_module_free(module);
}
static void test_undefined_temporary_return(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 7;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_use_before_definition(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN;
    at(module, 1)->source1 = 1;
    at(module, 2)->op = IR_CONST;
    at(module, 2)->destination = 1;
    at(module, 2)->constant_value = 3.0;
    at(module, 3)->op = IR_RETURN;
    at(module, 3)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_branch_only_temporary_after_merge(void){
    IrModule *module = manual_module(10);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 0;
    at(module, 3)->op = IR_JUMP; at(module, 3)->label = 1;
    at(module, 4)->op = IR_LABEL; at(module, 4)->label = 0;
    at(module, 5)->op = IR_CONST; at(module, 5)->destination = 2; at(module, 5)->constant_value = 10.0;
    at(module, 6)->op = IR_JUMP; at(module, 6)->label = 2;
    at(module, 7)->op = IR_LABEL; at(module, 7)->label = 1;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_RETURN; at(module, 9)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_temporary_defined_on_both_paths(void){
    IrModule *module = manual_module(11);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 0;
    at(module, 3)->op = IR_JUMP; at(module, 3)->label = 1;
    at(module, 4)->op = IR_LABEL; at(module, 4)->label = 0;
    at(module, 5)->op = IR_CONST; at(module, 5)->destination = 2; at(module, 5)->constant_value = 10.0;
    at(module, 6)->op = IR_JUMP; at(module, 6)->label = 2;
    at(module, 7)->op = IR_LABEL; at(module, 7)->label = 1;
    at(module, 8)->op = IR_CONST; at(module, 8)->destination = 2; at(module, 8)->constant_value = 20.0;
    at(module, 9)->op = IR_LABEL; at(module, 9)->label = 2;
    at(module, 10)->op = IR_RETURN; at(module, 10)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_loop_body_temporary_after_loop(void){
    IrModule *module = manual_module(10);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 0;
    at(module, 3)->op = IR_BRANCH; at(module, 3)->source1 = 1; at(module, 3)->label = 1;
    at(module, 4)->op = IR_JUMP; at(module, 4)->label = 2;
    at(module, 5)->op = IR_LABEL; at(module, 5)->label = 1;
    at(module, 6)->op = IR_CONST; at(module, 6)->destination = 2; at(module, 6)->constant_value = 9.0;
    at(module, 7)->op = IR_JUMP; at(module, 7)->label = 0;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_RETURN; at(module, 9)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_duplicate_labels(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_LABEL; at(module, 1)->label = 3;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 3;
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_DUPLICATE_LABEL);
    ir_module_free(module);
}
static void test_undefined_jump_target(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_JUMP; at(module, 1)->label = 9;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_LABEL);
    ir_module_free(module);
}
static void test_undefined_branch_target(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 9;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_LABEL);
    ir_module_free(module);
}
static void test_invalid_call_name(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->name = dup_text("");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
}
static void test_invalid_call_arguments(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->name = dup_text("sin");
    at(module, 1)->argument_count = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->name = dup_text("sin");
    at(module, 1)->arguments = calloc(1, sizeof(int));
    assert(at(module, 1)->arguments != NULL);
    at(module, 1)->arguments[0] = -3;
    at(module, 1)->argument_count = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_unknown_opcode(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = (IrOp)99;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_invalid_operator_kinds(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_BINARY; at(module, 1)->destination = 1; at(module, 1)->source1 = 0; at(module, 1)->source2 = 0;
    at(module, 1)->binary_op = (BinaryOp)99;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_UNARY; at(module, 1)->destination = 1; at(module, 1)->source1 = 0;
    at(module, 1)->unary_op = (UnaryOp)99;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_missing_operands(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_LOAD; at(module, 1)->destination = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_STORE; at(module, 1)->name = dup_text("x");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_MOV; at(module, 1)->destination = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_function_without_return(void){
    IrModule *module = manual_module(1);
    init_result_slot(module);
    assert(ir_validate(module) == IR_VALID_INVALID_RETURN);
    ir_module_free(module);
}
static void test_jump_to_self_without_return(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_LABEL; at(module, 1)->label = 0;
    at(module, 2)->op = IR_JUMP; at(module, 2)->label = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_RETURN);
    ir_module_free(module);
}
static void test_branch_as_last_instruction(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 0;
    at(module, 3)->op = IR_BRANCH; at(module, 3)->source1 = 1; at(module, 3)->label = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_RETURN);
    ir_module_free(module);
}
static void test_unreachable_return_only(void){
    IrModule *module = manual_module(5);
    init_result_slot(module);
    at(module, 1)->op = IR_JUMP; at(module, 1)->label = 0;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    at(module, 3)->op = IR_LABEL; at(module, 3)->label = 0;
    at(module, 4)->op = IR_JUMP; at(module, 4)->label = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_RETURN);
    ir_module_free(module);
}
static void test_valid_lowered_programs(void){
    const char *sources[] = {
        "fn fact(n) { let r = 1; let i = 1; while (i <= n) { r = r * i; i = i + 1 } return r }",
        "{ let x = 1; if (x > 0 && x < 10 || false) { x } else { 0 } }",
        "{ let i = 0; while (i < 3) { if (i == 1) { i = 9 } i = i + 1 } i }"
    };
    for (size_t i = 0; i < sizeof(sources) / sizeof(sources[0]); i++){
        IrModule *module = lower_ok(sources[i]);
        assert(ir_validate(module) == IR_VALID_OK);
        ir_module_free(module);
    }
}
static void test_multiple_function_namespaces(void){
    IrModule *module = lower_ok("{ fn f(x) { if (x) { return 1 } return 0 } fn g(x) { if (x) { return 2 } return 0 } f(1) }");
    assert(module->function_count == 3);
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_same_label_in_different_functions(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_LABEL; at(module, 1)->label = 0;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    IrFunction *functions = calloc(2, sizeof(*functions));
    assert(functions != NULL);
    functions[0] = module->functions[0];
    functions[1].name = dup_text("other");
    functions[1].instructions = calloc(3, sizeof(IrInstruction));
    assert(functions[1].instructions != NULL);
    functions[1].instruction_count = 3;
    for (size_t i = 0; i < 3; i++){
        functions[1].instructions[i].destination = -1;
        functions[1].instructions[i].source1 = -1;
        functions[1].instructions[i].source2 = -1;
        functions[1].instructions[i].label = -1;
    }
    functions[1].id = 1;
    functions[1].instructions[0].op = IR_CONST;
    functions[1].instructions[0].destination = 0;
    functions[1].instructions[1].op = IR_LABEL;
    functions[1].instructions[1].label = 0;
    functions[1].instructions[2].op = IR_RETURN;
    functions[1].instructions[2].source1 = 0;
    free(module->functions);
    module->functions = functions;
    module->function_count = 2;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static char *printed_text(const IrModule *module){
    FILE *file = tmpfile();
    assert(file != NULL);
    ir_print(file, module);
    rewind(file);
    char *buffer = malloc(8192);
    assert(buffer != NULL);
    size_t length = fread(buffer, 1, 8191, file);
    buffer[length] = '\0';
    fclose(file);
    return buffer;
}
static void test_validation_does_not_mutate_input(void){
    IrModule *module = lower_ok("fn f(x) { if (x) { return 1 } return 0 }");
    char *before = printed_text(module);
    size_t count_before = module->functions[1].instruction_count;
    int dest_before = module->functions[1].instructions[1].destination;
    assert(ir_validate(module) == IR_VALID_OK);
    char *after = printed_text(module);
    assert(strcmp(before, after) == 0);
    assert(module->functions[1].instruction_count == count_before);
    assert(module->functions[1].instructions[1].destination == dest_before);
    free(before);
    free(after);
    ir_module_free(module);
}
static void test_empty_module(void){
    IrModule *module = ir_module_new();
    assert(module != NULL);
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_null_functions_array(void){
    IrModule *module = ir_module_new();
    assert(module != NULL);
    module->function_count = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_MODULE);
    free(module);
}
static void test_invalid_parameter_metadata(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].parameter_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
    module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].parameters = calloc(1, sizeof(char *));
    assert(module->functions[0].parameters != NULL);
    module->functions[0].parameters[0] = dup_text("");
    module->functions[0].parameter_count = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_result_slot_wrong_first_op(void){
    IrModule *module = manual_module(2);
    at(module, 0)->op = IR_LOAD; at(module, 0)->destination = 0; at(module, 0)->name = dup_text("x");
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_RESULT_SLOT);
    ir_module_free(module);
}
static void test_lowered_factorial_validates(void){
    IrModule *module = lower_ok("fn fact(n) { let r = 1; let i = 1; while (i <= n) { r = r * i; i = i + 1 } return r }");
    assert(module->function_count == 2);
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_call_undefined_argument(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->name = dup_text("sin");
    at(module, 1)->arguments = calloc(1, sizeof(int));
    assert(at(module, 1)->arguments != NULL);
    at(module, 1)->arguments[0] = 9;
    at(module, 1)->argument_count = 1;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_store_undefined_temporary(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_STORE; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 8;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_branch_undefined_temporary(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_LABEL; at(module, 1)->label = 0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 9; at(module, 2)->label = 0;
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_binary_unary_undefined_sources(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_BINARY; at(module, 1)->destination = 1; at(module, 1)->source1 = 0; at(module, 1)->source2 = 7;
    at(module, 1)->binary_op = BINARY_ADD;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_UNARY; at(module, 1)->destination = 1; at(module, 1)->source1 = 6;
    at(module, 1)->unary_op = UNARY_NOT;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_lowered_short_circuit_validates(void){
    IrModule *module = lower_ok("{ let a = true && false; let b = true || false; a && b }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_loop_carried_temporary_valid(void){
    IrModule *module = manual_module(10);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 0;
    at(module, 3)->op = IR_BRANCH; at(module, 3)->source1 = 1; at(module, 3)->label = 1;
    at(module, 4)->op = IR_JUMP; at(module, 4)->label = 2;
    at(module, 5)->op = IR_LABEL; at(module, 5)->label = 1;
    at(module, 6)->op = IR_UNARY; at(module, 6)->destination = 2; at(module, 6)->source1 = 1; at(module, 6)->unary_op = UNARY_NOT;
    at(module, 7)->op = IR_JUMP; at(module, 7)->label = 0;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_RETURN; at(module, 9)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_repeated_validation(void){
    IrModule *module = lower_ok("{ let i = 0; while (i < 3) { if (i == 1) { i = 9 } i = i + 1 } }");
    for (int i = 0; i < 20; i++)
        assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_null_instructions_array(void){
    IrModule *module = manual_module(0);
    module->functions[0].instruction_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    module->functions[0].instruction_count = 0;
    ir_module_free(module);
}
static void test_negative_jump_label(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_JUMP;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_sparse_temporary_ids(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 99; at(module, 1)->constant_value = 3.0;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 99;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_unreachable_code_tolerated(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_CONST; at(module, 2)->destination = 1; at(module, 2)->constant_value = 5.0;
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_nested_control_flow_validates(void){
    IrModule *module = lower_ok("fn f(n) { let i = 0; while (i < n) { if (i == 3) { return i } i = i + 1 } return 0 }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_duplicate_declare_id(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_DECLARE; at(module, 1)->variable_id = 0; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_DECLARE; at(module, 2)->variable_id = 0; at(module, 2)->name = dup_text("x"); at(module, 2)->source1 = 0;
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_undeclared_load(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_LOAD; at(module, 1)->destination = 1; at(module, 1)->variable_id = 5; at(module, 1)->name = dup_text("x");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_VARIABLE);
    ir_module_free(module);
}
static void test_undeclared_store(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_STORE; at(module, 1)->variable_id = 4; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_VARIABLE);
    ir_module_free(module);
}
static void test_declare_load_store_valid(void){
    IrModule *module = manual_module(5);
    init_result_slot(module);
    at(module, 1)->op = IR_DECLARE; at(module, 1)->variable_id = 0; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_LOAD; at(module, 2)->destination = 1; at(module, 2)->variable_id = 0; at(module, 2)->name = dup_text("x");
    at(module, 3)->op = IR_STORE; at(module, 3)->variable_id = 0; at(module, 3)->name = dup_text("x"); at(module, 3)->source1 = 1;
    at(module, 4)->op = IR_RETURN; at(module, 4)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_declare_collides_with_parameter(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    module->functions[0].parameters = calloc(1, sizeof(char *));
    module->functions[0].parameter_ids = calloc(1, sizeof(int));
    assert(module->functions[0].parameters != NULL && module->functions[0].parameter_ids != NULL);
    module->functions[0].parameters[0] = dup_text("x");
    module->functions[0].parameter_ids[0] = 7;
    module->functions[0].parameter_count = 1;
    at(module, 1)->op = IR_DECLARE; at(module, 1)->variable_id = 7; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_duplicate_parameter_ids(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].parameters = calloc(2, sizeof(char *));
    module->functions[0].parameter_ids = calloc(2, sizeof(int));
    assert(module->functions[0].parameters != NULL && module->functions[0].parameter_ids != NULL);
    module->functions[0].parameters[0] = dup_text("a");
    module->functions[0].parameters[1] = dup_text("b");
    module->functions[0].parameter_ids[0] = 3;
    module->functions[0].parameter_ids[1] = 3;
    module->functions[0].parameter_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_branch_declare_after_merge(void){
    IrModule *module = manual_module(11);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 0;
    at(module, 3)->op = IR_JUMP; at(module, 3)->label = 1;
    at(module, 4)->op = IR_LABEL; at(module, 4)->label = 0;
    at(module, 5)->op = IR_DECLARE; at(module, 5)->variable_id = 0; at(module, 5)->name = dup_text("x"); at(module, 5)->source1 = 1;
    at(module, 6)->op = IR_JUMP; at(module, 6)->label = 2;
    at(module, 7)->op = IR_LABEL; at(module, 7)->label = 1;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_LOAD; at(module, 9)->destination = 2; at(module, 9)->variable_id = 0; at(module, 9)->name = dup_text("x");
    at(module, 10)->op = IR_RETURN; at(module, 10)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_VARIABLE);
    ir_module_free(module);
}
static void test_declare_in_both_branches(void){
    IrModule *module = manual_module(11);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 0;
    at(module, 3)->op = IR_JUMP; at(module, 3)->label = 1;
    at(module, 4)->op = IR_LABEL; at(module, 4)->label = 0;
    at(module, 5)->op = IR_DECLARE; at(module, 5)->variable_id = 0; at(module, 5)->name = dup_text("x"); at(module, 5)->source1 = 1;
    at(module, 6)->op = IR_JUMP; at(module, 6)->label = 2;
    at(module, 7)->op = IR_LABEL; at(module, 7)->label = 1;
    at(module, 8)->op = IR_DECLARE; at(module, 8)->variable_id = 1; at(module, 8)->name = dup_text("x"); at(module, 8)->source1 = 1;
    at(module, 9)->op = IR_LABEL; at(module, 9)->label = 2;
    at(module, 10)->op = IR_RETURN; at(module, 10)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_loop_declare_after_loop(void){
    IrModule *module = manual_module(10);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 0;
    at(module, 3)->op = IR_BRANCH; at(module, 3)->source1 = 1; at(module, 3)->label = 1;
    at(module, 4)->op = IR_JUMP; at(module, 4)->label = 2;
    at(module, 5)->op = IR_LABEL; at(module, 5)->label = 1;
    at(module, 6)->op = IR_DECLARE; at(module, 6)->variable_id = 0; at(module, 6)->name = dup_text("x"); at(module, 6)->source1 = 1;
    at(module, 7)->op = IR_JUMP; at(module, 7)->label = 0;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_RETURN; at(module, 9)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
    module = manual_module(11);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_LABEL; at(module, 2)->label = 0;
    at(module, 3)->op = IR_BRANCH; at(module, 3)->source1 = 1; at(module, 3)->label = 1;
    at(module, 4)->op = IR_JUMP; at(module, 4)->label = 2;
    at(module, 5)->op = IR_LABEL; at(module, 5)->label = 1;
    at(module, 6)->op = IR_DECLARE; at(module, 6)->variable_id = 0; at(module, 6)->name = dup_text("x"); at(module, 6)->source1 = 1;
    at(module, 7)->op = IR_JUMP; at(module, 7)->label = 0;
    at(module, 8)->op = IR_LABEL; at(module, 8)->label = 2;
    at(module, 9)->op = IR_LOAD; at(module, 9)->destination = 2; at(module, 9)->variable_id = 0; at(module, 9)->name = dup_text("x");
    at(module, 10)->op = IR_RETURN; at(module, 10)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_VARIABLE);
    ir_module_free(module);
}
static void test_sparse_variable_ids(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_DECLARE; at(module, 1)->variable_id = 99; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 0;
    at(module, 2)->op = IR_LOAD; at(module, 2)->destination = 1; at(module, 2)->variable_id = 99; at(module, 2)->name = dup_text("x");
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_declare_undefined_source_temp(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_DECLARE; at(module, 1)->variable_id = 0; at(module, 1)->name = dup_text("x"); at(module, 1)->source1 = 9;
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_UNDEFINED_TEMPORARY);
    ir_module_free(module);
}
static void test_same_declare_id_both_branches_rejected(void){
    IrModule *module = manual_module(11);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 1.0;
    at(module, 2)->op = IR_BRANCH; at(module, 2)->source1 = 1; at(module, 2)->label = 0;
    at(module, 3)->op = IR_JUMP; at(module, 3)->label = 1;
    at(module, 4)->op = IR_LABEL; at(module, 4)->label = 0;
    at(module, 5)->op = IR_DECLARE; at(module, 5)->variable_id = 0; at(module, 5)->name = dup_text("x"); at(module, 5)->source1 = 1;
    at(module, 6)->op = IR_JUMP; at(module, 6)->label = 2;
    at(module, 7)->op = IR_LABEL; at(module, 7)->label = 1;
    at(module, 8)->op = IR_DECLARE; at(module, 8)->variable_id = 0; at(module, 8)->name = dup_text("x"); at(module, 8)->source1 = 1;
    at(module, 9)->op = IR_LABEL; at(module, 9)->label = 2;
    at(module, 10)->op = IR_RETURN; at(module, 10)->source1 = 0;
    assert(ir_validate(module) == IR_VALID_INVALID_INSTRUCTION);
    ir_module_free(module);
}
static void test_null_parameter_ids(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].parameters = calloc(1, sizeof(char *));
    assert(module->functions[0].parameters != NULL);
    module->functions[0].parameters[0] = dup_text("x");
    module->functions[0].parameter_count = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_load_parameter_id_valid(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    module->functions[0].parameters = calloc(1, sizeof(char *));
    module->functions[0].parameter_ids = calloc(1, sizeof(int));
    assert(module->functions[0].parameters != NULL && module->functions[0].parameter_ids != NULL);
    module->functions[0].parameters[0] = dup_text("x");
    module->functions[0].parameter_ids[0] = 0;
    module->functions[0].parameter_count = 1;
    at(module, 1)->op = IR_LOAD; at(module, 1)->destination = 1; at(module, 1)->variable_id = 0; at(module, 1)->name = dup_text("x");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_lowered_relet_validates(void){
    IrModule *module = lower_ok("{ let x = 1; let x = 2; x }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_duplicate_function_ids(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    IrFunction *functions = calloc(2, sizeof(*functions));
    assert(functions != NULL);
    functions[0] = module->functions[0];
    functions[1].name = dup_text("other");
    functions[1].instructions = calloc(2, sizeof(IrInstruction));
    assert(functions[1].instructions != NULL);
    functions[1].instruction_count = 2;
    functions[1].instructions[0].op = IR_CONST;
    functions[1].instructions[0].destination = 0;
    functions[1].instructions[0].source1 = -1;
    functions[1].instructions[0].source2 = -1;
    functions[1].instructions[0].label = -1;
    functions[1].instructions[0].variable_id = -1;
    functions[1].instructions[0].function_id = -1;
    functions[1].instructions[1].op = IR_RETURN;
    functions[1].instructions[1].destination = -1;
    functions[1].instructions[1].source1 = 0;
    functions[1].instructions[1].source2 = -1;
    functions[1].instructions[1].label = -1;
    functions[1].instructions[1].variable_id = -1;
    functions[1].instructions[1].function_id = -1;
    free(module->functions);
    module->functions = functions;
    module->function_count = 2;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_same_name_distinct_ids_valid(void){
    IrModule *module = lower_ok("{ fn value() = 1; { fn value() = 2; value() } }");
    assert(module->function_count == 3);
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_missing_call_target(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = 99; at(module, 1)->name = dup_text("missing");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
}
static void test_invalid_builtin_identifier(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = -1; at(module, 1)->name = dup_text("nosuchbuiltin");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
}
static void test_manual_builtin_call_valid(void){
    IrModule *module = manual_module(4);
    init_result_slot(module);
    at(module, 1)->op = IR_CONST; at(module, 1)->destination = 1; at(module, 1)->constant_value = 0.0;
    at(module, 2)->op = IR_CALL; at(module, 2)->destination = 2; at(module, 2)->function_id = -1; at(module, 2)->name = dup_text("sin");
    at(module, 2)->arguments = calloc(1, sizeof(int));
    assert(at(module, 2)->arguments != NULL);
    at(module, 2)->arguments[0] = 1;
    at(module, 2)->argument_count = 1;
    at(module, 3)->op = IR_RETURN; at(module, 3)->source1 = 2;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_function_id_minus_two(void){
    /* -2 is the external C call marker (valid with a symbol name);
     * -3 remains invalid. */
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = -2; at(module, 1)->name = dup_text("some_c_function");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
    module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = -3; at(module, 1)->name = dup_text("sin");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
}
static void test_builtin_name_case_sensitive(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = -1; at(module, 1)->name = dup_text("Sin");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_CALL);
    ir_module_free(module);
}
static void test_negative_function_id(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].id = -1;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
static void test_lowered_mutual_recursion_valid(void){
    IrModule *module = lower_ok("{ fn even(n) { if (n == 0) { return true } return odd(n - 1) } fn odd(n) { if (n == 0) { return false } return even(n - 1) } even(4) }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_user_call_debug_name_ignored(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = 0; at(module, 1)->name = dup_text("whatever");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_sparse_function_id_valid(void){
    IrModule *module = manual_module(2);
    init_result_slot(module);
    at(module, 1)->op = IR_RETURN; at(module, 1)->source1 = 0;
    module->functions[0].id = 42;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_lowered_nested_functions_valid(void){
    IrModule *module = lower_ok("fn outer() { fn inner(x) { return x + 1 } return inner(41) }");
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_manual_self_call_valid(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_CALL; at(module, 1)->destination = 1; at(module, 1)->function_id = 0; at(module, 1)->name = dup_text("main");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    assert(ir_validate(module) == IR_VALID_OK);
    ir_module_free(module);
}
static void test_capture_source_missing(void){
    IrModule *module = manual_module(3);
    init_result_slot(module);
    at(module, 1)->op = IR_LOAD; at(module, 1)->destination = 1; at(module, 1)->variable_id = 0; at(module, 1)->name = dup_text("x");
    at(module, 2)->op = IR_RETURN; at(module, 2)->source1 = 1;
    module->functions[0].captures = calloc(1, sizeof(IrCapture));
    assert(module->functions[0].captures != NULL);
    module->functions[0].captures[0].local_id = 0;
    module->functions[0].captures[0].function_id = 99;
    module->functions[0].captures[0].variable_id = 0;
    module->functions[0].capture_count = 1;
    assert(ir_validate(module) == IR_VALID_INVALID_FUNCTION);
    ir_module_free(module);
}
int main(void){
    test_valid_lowered_ir();
    test_valid_manual_ir();
    test_null_module_and_status_strings();
    test_invalid_function_metadata();
    test_duplicate_function_names();
    test_invalid_result_slot();
    test_undefined_temporary_return();
    test_use_before_definition();
    test_branch_only_temporary_after_merge();
    test_temporary_defined_on_both_paths();
    test_loop_body_temporary_after_loop();
    test_duplicate_labels();
    test_undefined_jump_target();
    test_undefined_branch_target();
    test_invalid_call_name();
    test_invalid_call_arguments();
    test_unknown_opcode();
    test_invalid_operator_kinds();
    test_missing_operands();
    test_function_without_return();
    test_jump_to_self_without_return();
    test_branch_as_last_instruction();
    test_unreachable_return_only();
    test_valid_lowered_programs();
    test_multiple_function_namespaces();
    test_same_label_in_different_functions();
    test_validation_does_not_mutate_input();
    test_empty_module();
    test_null_functions_array();
    test_invalid_parameter_metadata();
    test_result_slot_wrong_first_op();
    test_lowered_factorial_validates();
    test_call_undefined_argument();
    test_store_undefined_temporary();
    test_branch_undefined_temporary();
    test_binary_unary_undefined_sources();
    test_lowered_short_circuit_validates();
    test_loop_carried_temporary_valid();
    test_repeated_validation();
    test_null_instructions_array();
    test_negative_jump_label();
    test_sparse_temporary_ids();
    test_unreachable_code_tolerated();
    test_nested_control_flow_validates();
    test_duplicate_declare_id();
    test_undeclared_load();
    test_undeclared_store();
    test_declare_load_store_valid();
    test_declare_collides_with_parameter();
    test_duplicate_parameter_ids();
    test_branch_declare_after_merge();
    test_declare_in_both_branches();
    test_loop_declare_after_loop();
    test_sparse_variable_ids();
    test_declare_undefined_source_temp();
    test_same_declare_id_both_branches_rejected();
    test_null_parameter_ids();
    test_load_parameter_id_valid();
    test_lowered_relet_validates();
    test_duplicate_function_ids();
    test_same_name_distinct_ids_valid();
    test_missing_call_target();
    test_invalid_builtin_identifier();
    test_manual_builtin_call_valid();
    test_function_id_minus_two();
    test_builtin_name_case_sensitive();
    test_negative_function_id();
    test_lowered_mutual_recursion_valid();
    test_user_call_debug_name_ignored();
    test_sparse_function_id_valid();
    test_capture_source_missing();
    test_lowered_nested_functions_valid();
    test_manual_self_call_valid();
    puts("ir validation tests passed");
    return 0;
}
