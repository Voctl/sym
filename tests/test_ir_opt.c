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
#include "ir_interpreter.h"
#include "ir_opt.h"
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
static const IrFunction *find_function(const IrModule *module, const char *name){
    for (size_t i = 0; i < module->function_count; i++){
        if (strcmp(module->functions[i].name, name) == 0)
            return &module->functions[i];
    }
    return NULL;
}
static size_t count_op(const IrFunction *function, IrOp op){
    size_t count = 0;
    for (size_t i = 0; i < function->instruction_count; i++){
        if (function->instructions[i].op == op)
            count++;
    }
    return count;
}
static IrInterpreterStatus interpret_module(const IrModule *module, double *result){
    return ir_interpret(module, result);
}
static void check_equiv(const char *source, double expected){
    IrModule *original = lower_ok(source);
    IrModule *optimized = NULL;
    assert(ir_optimize_module(original, NULL, &optimized) == IR_OPT_OK);
    assert(optimized != NULL);
    assert(ir_validate(optimized) == IR_VALID_OK);
    double before = 0.0;
    double after = 0.0;
    assert(interpret_module(original, &before) == IR_INTERPRETER_OK);
    assert(interpret_module(optimized, &after) == IR_INTERPRETER_OK);
    assert(before == expected);
    assert(after == expected);
    ir_module_free(original);
    ir_module_free(optimized);
}
static void test_constant_folding_execution(void){
    check_equiv("{ let x = 2 + 3 * 4; x }", 14);
    IrModule *module = lower_ok("{ let x = 2 + 3 * 4; x }");
    IrModule *optimized = NULL;
    IrOptOptions options = ir_opt_default_options();
    options.dead_code = 0;
    options.constant_propagation = 0;
    options.copy_propagation = 0;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    const IrFunction *main_fn = find_function(optimized, "main");
    assert(main_fn != NULL);
    int folded = 0;
    for (size_t i = 0; i < main_fn->instruction_count; i++){
        if (main_fn->instructions[i].op == IR_CONST && main_fn->instructions[i].constant_value == 14.0)
            folded = 1;
    }
    assert(folded);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_constant_propagation_execution(void){
    check_equiv("{ let a = 5; let b = a + 1; b }", 6);
    IrModule *module = lower_ok("{ let b = 5 + 5; b }");
    IrModule *optimized = NULL;
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.constant_propagation = 1;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    const IrFunction *main_fn = find_function(optimized, "main");
    int found = 0;
    for (size_t i = 0; i < main_fn->instruction_count; i++){
        if (main_fn->instructions[i].op == IR_BINARY && main_fn->instructions[i].source1 == main_fn->instructions[i].source2)
            found = 1;
    }
    assert(found);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_copy_propagation_execution(void){
    check_equiv("{ let x = 5; x }", 5);
    IrModule *module = lower_ok("{ let x = 5; x }");
    IrModule *optimized = NULL;
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.copy_propagation = 1;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    const IrFunction *main_fn = find_function(optimized, "main");
    assert(main_fn->instructions[main_fn->instruction_count - 1].op == IR_RETURN);
    assert(main_fn->instructions[main_fn->instruction_count - 1].source1 != 0);
    double result = 0.0;
    assert(ir_interpret(optimized, &result) == IR_INTERPRETER_OK && result == 5.0);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_algebraic_identities(void){
    check_equiv("{ let x = 7; (x * 1) + (x / 1) }", 14);
    IrModule *module = lower_ok("{ let x = 7; (x * 1) + (x / 1) }");
    IrModule *optimized = NULL;
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.algebraic = 1;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    const IrFunction *main_fn = find_function(optimized, "main");
    assert(count_op(main_fn, IR_BINARY) == 1);
    int movs = 0;
    for (size_t i = 0; i < main_fn->instruction_count; i++){
        if (main_fn->instructions[i].op == IR_MOV)
            movs++;
    }
    assert(movs >= 2);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_unreachable_elimination(void){
    const char *source = "{ fn f() { return 1; { 2 } } f() }";
    check_equiv(source, 1);
    IrModule *module = lower_ok(source);
    size_t before = find_function(module, "f")->instruction_count;
    IrModule *optimized = NULL;
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.unreachable_code = 1;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    assert(find_function(optimized, "f")->instruction_count < before);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_dead_code_elimination(void){
    check_equiv("{ fn f() { let x = 1 < 2; return 7 } f() }", 7);
    IrModule *module = ir_module_new();
    assert(module != NULL);
    module->functions = calloc(1, sizeof(*module->functions));
    assert(module->functions != NULL);
    module->function_count = 1;
    IrFunction *fn = &module->functions[0];
    fn->name = malloc(5);
    assert(fn->name != NULL);
    memcpy(fn->name, "main", 5);
    fn->lexical_parent_id = -1;
    fn->instructions = calloc(4, sizeof(IrInstruction));
    assert(fn->instructions != NULL);
    fn->instruction_count = 4;
    for (size_t i = 0; i < 4; i++){
        fn->instructions[i].destination = -1;
        fn->instructions[i].source1 = -1;
        fn->instructions[i].source2 = -1;
        fn->instructions[i].label = -1;
        fn->instructions[i].variable_id = -1;
        fn->instructions[i].function_id = -1;
    }
    fn->instructions[0].op = IR_CONST; fn->instructions[0].destination = 0;
    fn->instructions[1].op = IR_CONST; fn->instructions[1].destination = 1; fn->instructions[1].constant_value = 5.0;
    fn->instructions[2].op = IR_CONST; fn->instructions[2].destination = 2; fn->instructions[2].constant_value = 7.0;
    fn->instructions[3].op = IR_RETURN; fn->instructions[3].source1 = 2;
    IrModule *optimized = NULL;
    IrOptOptions options;
    memset(&options, 0, sizeof(options));
    options.dead_code = 1;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    assert(count_op(find_function(optimized, "main"), IR_CONST) == 2);
    double optimized_result = 0.0;
    assert(ir_interpret(optimized, &optimized_result) == IR_INTERPRETER_OK && optimized_result == 7.0);
    ir_module_free(module);
    ir_module_free(optimized);
    check_equiv("{ fn g() { return 1 } g(); 7 }", 7);
    module = lower_ok("{ fn g() { return 1 } g(); 7 }");
    optimized = NULL;
    assert(ir_optimize_module(module, &options, &optimized) == IR_OPT_OK);
    assert(count_op(find_function(optimized, "main"), IR_CALL) == 1);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_optimize_function_api(void){
    IrModule *module = lower_ok("fn f(x) { return x + 0 }");
    const IrFunction *input = find_function(module, "f");
    IrFunction *optimized = NULL;
    assert(ir_optimize_function(input, NULL, &optimized) == IR_OPT_OK);
    assert(optimized != NULL && optimized != input);
    assert(optimized->id == input->id);
    free(optimized->name);
    optimized->name = NULL;
    for (size_t i = 0; i < optimized->parameter_count; i++)
        free(optimized->parameters[i]);
    free(optimized->parameters);
    optimized->parameters = NULL;
    free(optimized->parameter_ids);
    optimized->parameter_ids = NULL;
    free(optimized->captures);
    optimized->captures = NULL;
    for (size_t i = 0; i < optimized->instruction_count; i++){
        free(optimized->instructions[i].name);
        free(optimized->instructions[i].arguments);
    }
    free(optimized->instructions);
    free(optimized);
    assert(ir_optimize_function(NULL, NULL, &optimized) == IR_OPT_INVALID_MODULE);
    assert(ir_optimize_function(input, NULL, NULL) == IR_OPT_INVALID_MODULE);
    IrModule *null_module = (IrModule *)1;
    assert(ir_optimize_module(NULL, NULL, &null_module) == IR_OPT_INVALID_MODULE);
    assert(null_module == NULL);
    ir_module_free(module);
}
static void test_loop_program_optimized_equivalence(void){
    check_equiv("{ let i = 0; let total = 0; while (i < 6) { if (i == 0 || i == 2 || i == 4) { total = total + 1 } i = i + 1 } total }", 3);
}
static void test_short_circuit_and_errors_preserved(void){
    check_equiv("{ false && (1 / 0) }", 0);
    check_equiv("{ true || (1 / 0) }", 1);
    IrModule *module = lower_ok("1 / 0");
    IrModule *optimized = NULL;
    assert(ir_optimize_module(module, NULL, &optimized) == IR_OPT_OK);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_RUNTIME_ERROR);
    assert(ir_interpret(optimized, &result) == IR_INTERPRETER_RUNTIME_ERROR);
    ir_module_free(module);
    ir_module_free(optimized);
}
static void test_random_arithmetic_equivalence(void){
    unsigned int state = 12345u;
    const char *ops[] = {"+", "-", "*"};
    for (int iter = 0; iter < 100; iter++){
        int values[4];
        for (int k = 0; k < 4; k++){
            state = state * 1664525u + 1013904223u;
            values[k] = (int)((state >> 16) % 20);
        }
        char source[256];
        snprintf(source, sizeof(source), "{ let x = %d; let y = %d; (x %s %d) %s (y %s %d) }",
            values[0], values[1], ops[iter % 3], values[2], ops[(iter + 1) % 3], ops[(iter + 2) % 3], values[3]);
        IrModule *original = lower_ok(source);
        IrModule *optimized = NULL;
        assert(ir_optimize_module(original, NULL, &optimized) == IR_OPT_OK);
        double before = 0.0;
        double after = 0.0;
        assert(ir_interpret(original, &before) == IR_INTERPRETER_OK);
        assert(ir_interpret(optimized, &after) == IR_INTERPRETER_OK);
        assert(before == after);
        ir_module_free(original);
        ir_module_free(optimized);
    }
}
int main(void){
    test_constant_folding_execution();
    test_constant_propagation_execution();
    test_copy_propagation_execution();
    test_algebraic_identities();
    test_unreachable_elimination();
    test_dead_code_elimination();
    test_optimize_function_api();
    test_loop_program_optimized_equivalence();
    test_short_circuit_and_errors_preserved();
    test_random_arithmetic_equivalence();
    puts("ir optimizer tests passed");
    return 0;
}
