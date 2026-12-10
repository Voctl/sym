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
static void test_branches_and_loops(void){
    MirModule *mir = lower_mir("{ let x = 5; if (x > 3) { x = 1 } else { x = 2 } x }");
    const MirFunction *main_fn = find_function(mir, "main");
    assert(main_fn->block_count >= 3);
    assert(count_op(mir, MIR_BRANCH) >= 1);
    assert(count_op(mir, MIR_CMP) >= 1);
    {
        int saw_bool_cmp = 0;
        for (size_t f = 0; f < mir->function_count; f++){
            for (size_t b = 0; b < mir->functions[f].block_count; b++){
                for (size_t i = 0; i < mir->functions[f].blocks[b].instruction_count; i++){
                    const MirInstruction *instruction = &mir->functions[f].blocks[b].instructions[i];
                    if (instruction->op == MIR_CMP && instruction->kind == MIR_VALUE_BOOL)
                        saw_bool_cmp = 1;
                }
            }
        }
        assert(saw_bool_cmp);
    }
    int saw_two_successors = 0;
    for (size_t b = 0; b < main_fn->block_count; b++){
        if (main_fn->blocks[b].instruction_count &&
            main_fn->blocks[b].instructions[main_fn->blocks[b].instruction_count - 1].op == MIR_BRANCH &&
            main_fn->blocks[b].successor_count == 2)
            saw_two_successors = 1;
    }
    assert(saw_two_successors);
    mir_module_free(mir);
    mir = lower_mir("{ let i = 0; while (i < 3) { i = i + 1 } i }");
    main_fn = find_function(mir, "main");
    assert(main_fn->block_count >= 3);
    int saw_back_edge = 0;
    for (size_t b = 0; b < main_fn->block_count; b++){
        for (size_t s = 0; s < main_fn->blocks[b].successor_count; s++){
            if (main_fn->blocks[b].successor_ids[s] < (int)b)
                saw_back_edge = 1;
        }
    }
    assert(saw_back_edge);
    assert(count_op(mir, MIR_JUMP) >= 1);
    mir_module_free(mir);
}
static void test_unary_logical_and_conversions(void){
    MirModule *mir = lower_mir("{ let a = -5; let b = !0; let c = (1 < 2) + 5; let d = 2 ^ 3; -a + b + c + d }");
    assert(count_op(mir, MIR_NEG) >= 1);
    assert(count_op(mir, MIR_NOT) >= 1);
    assert(count_op(mir, MIR_CMP) >= 1);
    {
        int saw_bool_cmp = 0;
        for (size_t f = 0; f < mir->function_count; f++){
            for (size_t b = 0; b < mir->functions[f].block_count; b++){
                for (size_t i = 0; i < mir->functions[f].blocks[b].instruction_count; i++){
                    const MirInstruction *instruction = &mir->functions[f].blocks[b].instructions[i];
                    if (instruction->op == MIR_CMP && instruction->kind == MIR_VALUE_BOOL)
                        saw_bool_cmp = 1;
                }
            }
        }
        assert(saw_bool_cmp);
    }
    assert(count_op(mir, MIR_POW) >= 1);
    mir_module_free(mir);
    mir = lower_mir("{ let x = sin(0) + pow(2, 3); x }");
    int saw_builtin = 0;
    int saw_pow_args = 0;
    for (size_t f = 0; f < mir->function_count; f++){
        for (size_t b = 0; b < mir->functions[f].block_count; b++){
            for (size_t i = 0; i < mir->functions[f].blocks[b].instruction_count; i++){
                const MirInstruction *instruction = &mir->functions[f].blocks[b].instructions[i];
                if (instruction->op == MIR_CALL && instruction->function_id == -1){
                    saw_builtin = 1;
                    if (strcmp(instruction->name, "pow") == 0)
                        saw_pow_args = instruction->argument_count == 2;
                }
            }
        }
    }
    assert(saw_builtin && saw_pow_args);
    mir_module_free(mir);
}
static void test_recursion_and_calls(void){
    MirModule *mir = lower_mir("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(5) }");
    const MirFunction *fact = find_function(mir, "fact");
    const MirFunction *main_fn = find_function(mir, "main");
    assert(fact != NULL && main_fn != NULL);
    assert(fact->id != main_fn->id);
    assert(fact->parameter_count == 1);
    assert(fact->parameters[0].vreg == 0);
    assert(fact->parameters[0].kind == MIR_VALUE_FLOAT);
    assert(strcmp(fact->parameters[0].name, "n") == 0);
    assert(fact->return_kind == MIR_VALUE_FLOAT);
    int saw_self_call = 0;
    int saw_main_call = 0;
    for (size_t f = 0; f < mir->function_count; f++){
        for (size_t b = 0; b < mir->functions[f].block_count; b++){
            for (size_t i = 0; i < mir->functions[f].blocks[b].instruction_count; i++){
                const MirInstruction *instruction = &mir->functions[f].blocks[b].instructions[i];
                if (instruction->op == MIR_CALL && instruction->function_id == fact->id){
                    assert(instruction->argument_count == 1);
                    if (mir->functions[f].id == fact->id)
                        saw_self_call = 1;
                    if (mir->functions[f].id == main_fn->id)
                        saw_main_call = 1;
                }
            }
        }
    }
    assert(saw_self_call && saw_main_call);
    int saw_param_store = 0;
    {
        const MirBasicBlock *entry = &fact->blocks[0];
        for (size_t i = 0; i < entry->instruction_count; i++){
            const MirInstruction *instruction = &entry->instructions[i];
            if (instruction->op == MIR_STORE && instruction->slot_id == fact->parameters[0].variable_id && instruction->source1 == fact->parameters[0].vreg)
                saw_param_store = 1;
        }
    }
    assert(saw_param_store);
    mir_module_free(mir);
}
static void test_nested_captures(void){
    IrModule *module = NULL;
    MirModule *mir = lower_mir_ok("{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() }", &module);
    const MirFunction *main_fn = find_function(mir, "main");
    const MirFunction *inc = find_function(mir, "inc");
    assert(main_fn != NULL && inc != NULL);
    assert(inc->lexical_parent_id == main_fn->id);
    assert(inc->capture_count == 1);
    assert(inc->captures[0].function_id == main_fn->id);
    int saw_owner_slot = 0;
    for (size_t i = 0; i < main_fn->slot_count; i++){
        if (main_fn->slots[i].variable_id == inc->captures[0].variable_id)
            saw_owner_slot = 1;
    }
    assert(saw_owner_slot);
    int saw_capture_slot = 0;
    for (size_t i = 0; i < inc->slot_count; i++){
        if (inc->slots[i].slot_id == inc->captures[0].slot_id)
            saw_capture_slot = 1;
    }
    assert(saw_capture_slot);
    mir_module_free(mir);
    ir_module_free(module);
}
static void print_module_to_buffer(const MirModule *mir, char *buffer, size_t capacity){
    FILE *file = tmpfile();
    assert(file != NULL);
    mir_print(file, mir);
    rewind(file);
    size_t length = fread(buffer, 1, capacity - 1, file);
    buffer[length] = '\0';
    fclose(file);
    assert(length > 0);
}
static void test_determinism_and_input_unchanged(void){
    Stmt *stmt = parse_stmt("{ fn f(x) { return x + 1 } f(41) }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    char before[8192];
    FILE *file = tmpfile();
    assert(file != NULL);
    ir_print(file, module);
    rewind(file);
    size_t length = fread(before, 1, sizeof(before) - 1, file);
    before[length] = '\0';
    fclose(file);
    MirModule *first = NULL;
    MirModule *second = NULL;
    assert(mir_lower(module, &first) == MIR_LOWER_OK);
    assert(mir_lower(module, &second) == MIR_LOWER_OK);
    char first_text[16384];
    char second_text[16384];
    print_module_to_buffer(first, first_text, sizeof(first_text));
    print_module_to_buffer(second, second_text, sizeof(second_text));
    assert(strcmp(first_text, second_text) == 0);
    char after[8192];
    file = tmpfile();
    assert(file != NULL);
    ir_print(file, module);
    rewind(file);
    length = fread(after, 1, sizeof(after) - 1, file);
    after[length] = '\0';
    fclose(file);
    assert(strcmp(before, after) == 0);
    mir_module_free(first);
    mir_module_free(second);
    ir_module_free(module);
}
static void test_locations_and_invalid_lowering(void){
    MirModule *mir = lower_mir("{\nlet x = 1\nx + 1 }");
    int saw_second_line = 0;
    for (size_t f = 0; f < mir->function_count; f++){
        for (size_t b = 0; b < mir->functions[f].block_count; b++){
            for (size_t i = 0; i < mir->functions[f].blocks[b].instruction_count; i++){
                if (mir->functions[f].blocks[b].instructions[i].line == 2)
                    saw_second_line = 1;
            }
        }
    }
    assert(saw_second_line);
    mir_module_free(mir);
    MirModule *out = (MirModule *)1;
    assert(mir_lower(NULL, &out) == MIR_LOWER_INVALID_MODULE);
    assert(out == NULL);
    Stmt *stmt = parse_stmt("if (true) { 1 } else { 2 }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    int first_label = -1;
    for (size_t i = 0; i < module->functions[0].instruction_count; i++){
        if (module->functions[0].instructions[i].op == IR_LABEL){
            if (first_label < 0)
                first_label = module->functions[0].instructions[i].label;
            else
                module->functions[0].instructions[i].label = first_label;
        }
    }
    out = (MirModule *)1;
    assert(mir_lower(module, &out) == MIR_LOWER_INVALID_IR);
    assert(out == NULL);
    assert(strcmp(mir_lower_status_string(MIR_LOWER_INVALID_IR), "invalid IR") == 0);
    assert(mir_lower_status_string((MirLowerStatus)999) != NULL);
    ir_module_free(module);
}
int main(void){
    test_arithmetic_and_variables();
    test_shadowing_slots();
    test_branches_and_loops();
    test_unary_logical_and_conversions();
    test_recursion_and_calls();
    test_nested_captures();
    test_determinism_and_input_unchanged();
    test_locations_and_invalid_lowering();
    puts("mir tests passed");
    return 0;
}
