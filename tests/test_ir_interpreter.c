#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"
#include "tokenizer.h"
#include "ast.h"
#include "environment.h"
#include "eval.h"
#include "ir.h"
#include "ir_lower.h"
#include "ir_interpreter.h"
#include "semantic.h"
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
static double interpret_ok(const char *source){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK);
    ir_module_free(module);
    return result;
}
static double eval_ok(const char *source){
    Stmt *stmt = parse_stmt(source);
    Environment env;
    double result = 0.0;
    environment_init(&env);
    assert(eval_statement(stmt, &env, &result) == EVAL_OK);
    environment_free(&env);
    stmt_free(stmt);
    return result;
}
static void check_both(const char *source, double expected){
    assert(eval_ok(source) == expected);
    assert(interpret_ok(source) == expected);
}
static void check_ir(const char *source, double expected){
    assert(interpret_ok(source) == expected);
}
static void check_status(const char *source, IrInterpreterStatus expected){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    assert(ir_interpret(module, &result) == expected);
    ir_module_free(module);
}
static void check_lower_invalid(const char *source){
    Stmt *stmt = parse_stmt(source);
    IrModule *module = (IrModule *)1;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_INVALID_AST);
    assert(module == NULL);
    stmt_free(stmt);
}
static void test_constants_and_arithmetic(void){
    check_both("{ let x = 10; let y = 20; x + y * 2 }", 50);
    check_both("42", 42);
    check_both("{ 2 + 3 * 4 - 1 }", 13);
}
static void test_unary_comparison_logical(void){
    check_both("{ -5 + +3 }", -2);
    check_both("{ !true }", 0);
    check_both("{ !0 }", 1);
    check_both("{ 1 < 2 == true }", 1);
    check_both("{ 3 >= 4 || 2 == 2 }", 1);
    check_both("{ let x = 5; x > 3 && x < 10 }", 1);
}
static void test_load_store_assignment(void){
    check_both("{ let x = 1; x = x + 41; x }", 42);
    check_both("{ let x = 10; { x = 20 } x }", 20);
}
static void test_if_else_execution(void){
    check_both("{ let x = 15; if (x > 10) { x + 1 } else { x - 1 } }", 16);
    check_both("{ let x = 5; if (x > 10) { x + 1 } else { x - 1 } }", 4);
    check_both("if (false) { 42 }", 0);
}
static void test_while_execution(void){
    check_both("{ let i = 0; while (i < 5) { i = i + 1 } i }", 5);
    check_both("{ let i = 10; while (i < 5) { i = i + 1 } i }", 10);
    check_both("{ let i = 0; let s = 0; while (i < 4) { s = s + i; i = i + 1 } s }", 6);
}
static void test_short_circuit_execution(void){
    check_ir("{ false && (1 / 0) }", 0);
    check_ir("{ true || (1 / 0) }", 1);
    check_ir("{ let x = 0; false && x }", 0);
    check_both("{ let x = 0; x != 0 && 10 / x > 1 }", 0);
}
static void test_function_execution(void){
    check_both("{ fn square(x) = x ^ 2; square(5) }", 25);
    check_both("{ fn double(x) { return x * 2 } double(21) }", 42);
    check_both("{ fn no_return() { let x = 5; x + 1 } no_return() }", 6);
    check_both("{ fn bare() { return } bare() }", 0);
}
static void test_recursive_execution(void){
    check_both("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(5) }", 120);
    check_both("{ fn fib(n) { if (n < 2) { return n } return fib(n - 1) + fib(n - 2) } fib(10) }", 55);
}
static void test_builtin_execution(void){
    check_both("sqrt(16) + pow(2, 3)", 12);
    check_both("sin(0) + cos(0) + floor(2.7)", 3);
    check_both("abs(-5) + exp(0)", 6);
    check_both("log(1) + log10(100)", 2);
}
static void test_runtime_errors(void){
    check_status("1 / 0", IR_INTERPRETER_RUNTIME_ERROR);
    check_lower_invalid("missing_variable");
    check_lower_invalid("missing_function(1)");
    check_status("{ fn f(x) { return x } f(1, 2) }", IR_INTERPRETER_INVALID_ARGUMENT_COUNT);
    check_status("sin(1, 2)", IR_INTERPRETER_INVALID_ARGUMENT_COUNT);
    check_status("pow(2)", IR_INTERPRETER_INVALID_ARGUMENT_COUNT);
    check_status("sqrt(-1)", IR_INTERPRETER_RUNTIME_ERROR);
}
static void test_infinite_loop_limit(void){
    check_status("while (true) { }", IR_INTERPRETER_LOOP_LIMIT);
    check_status("{ let i = 0; while (true) { i = i + 1 } }", IR_INTERPRETER_LOOP_LIMIT);
}
static void test_recursion_limit(void){
    check_status("{ fn loop(x) { return loop(x) } loop(1) }", IR_INTERPRETER_RECURSION_LIMIT);
    check_status("{ fn loop(x) = loop(x); loop(1) }", IR_INTERPRETER_RECURSION_LIMIT);
}
static void test_invalid_ir_rejected(void){
    double result = 0.0;
    assert(ir_interpret(NULL, &result) == IR_INTERPRETER_INVALID_MODULE);
    assert(ir_interpret(NULL, NULL) == IR_INTERPRETER_INVALID_MODULE);
    IrModule *module = ir_module_new();
    assert(module != NULL);
    assert(ir_interpret(module, &result) == IR_INTERPRETER_UNDEFINED_FUNCTION);
    ir_module_free(module);
    assert(strcmp(ir_interpreter_status_string(IR_INTERPRETER_LOOP_LIMIT), "loop limit exceeded") == 0);
    assert(strcmp(ir_interpreter_status_string(IR_INTERPRETER_OK), "ok") == 0);
}
static IrModule *manual_module(size_t instruction_count){
    IrModule *module = ir_module_new();
    assert(module != NULL);
    module->functions = calloc(1, sizeof(*module->functions));
    assert(module->functions != NULL);
    module->function_count = 1;
    IrFunction *fn = &module->functions[0];
    fn->name = malloc(5);
    fn->lexical_parent_id = -1;
    assert(fn->name != NULL);
    memcpy(fn->name, "main", 5);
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
    fn->instructions[0].op = IR_CONST;
    fn->instructions[0].destination = 0;
    return module;
}
static void test_manual_invalid_ir(void){
    double result = 0.0;
    IrModule *module = manual_module(3);
    module->functions[0].instructions[1].op = IR_LABEL;
    module->functions[0].instructions[1].label = 0;
    module->functions[0].instructions[2].op = IR_LABEL;
    module->functions[0].instructions[2].label = 0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_INVALID_IR);
    ir_module_free(module);
    module = manual_module(2);
    module->functions[0].instructions[1].op = IR_RETURN;
    module->functions[0].instructions[1].source1 = 7;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_INVALID_IR);
    ir_module_free(module);
}
static void test_sparse_temporary_execution(void){
    IrModule *module = manual_module(5);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 99; ins[1].constant_value = 40.0;
    ins[2].op = IR_CONST; ins[2].destination = 7; ins[2].constant_value = 2.0;
    ins[3].op = IR_BINARY; ins[3].destination = 42; ins[3].source1 = 99; ins[3].source2 = 7; ins[3].binary_op = BINARY_ADD;
    ins[4].op = IR_RETURN; ins[4].source1 = 42;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 42.0);
    ir_module_free(module);
}
static void test_independent_call_frames(void){
    check_both("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(3) + fact(3) + fact(2) }", 14);
}
static void test_result_slot_if_regressions(void){
    check_both("{ fn f() { if (false) { 42 } } f() }", 0);
    check_both("{ fn f() { 7; if (false) { 9 } } f() }", 0);
    check_both("{ fn f() { if (true) { 42 } } f() }", 42);
}
static void test_result_slot_while_regressions(void){
    check_both("{ fn f() { while (false) { 42 } } f() }", 0);
    check_both("{ fn f() { 7; while (false) { 9 } } f() }", 0);
    check_both("{ fn f() { let i = 0; while (i < 3) { i = i + 1; i * 10 } } f() }", 30);
}
static void test_empty_and_explicit_control_returns(void){
    check_both("{ fn f() { {} } f() }", 0);
    check_both("{ fn f() { 5; {} } }", 0);
    check_both("{ fn f(n) { while (true) { if (n > 0) { return 9 } } return 0 } f(1) }", 9);
}
static void test_shadowing_matches_evaluator(void){
    check_both("{ let x = 1; { let x = 2 }; x }", 1);
}
static void test_closure_execution(void){
    check_both("{ let base = 100; fn addbase(x) { return x + base } addbase(1) }", 101);
}
static void test_store_creates_variable(void){
    check_lower_invalid("y = 10");
}
static void test_repeated_interpretation_deterministic(void){
    Stmt *stmt = parse_stmt("{ let i = 0; let s = 0; while (i < 4) { s = s + i; i = i + 1 } s }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    for (int i = 0; i < 20; i++){
        double result = 0.0;
        assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 6.0);
    }
    ir_module_free(module);
    stmt_free(stmt);
}
static void test_error_cleanup_and_reuse(void){
    Stmt *stmt = parse_stmt("1 / 0");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_RUNTIME_ERROR);
    assert(ir_interpret(module, &result) == IR_INTERPRETER_RUNTIME_ERROR);
    assert(module->function_count == 1);
    ir_module_free(module);
    stmt_free(stmt);
    check_both("40 + 2", 42);
}
static void test_status_strings(void){
    assert(strcmp(ir_interpreter_status_string(IR_INTERPRETER_OK), "ok") == 0);
    assert(strcmp(ir_interpreter_status_string(IR_INTERPRETER_LOOP_LIMIT), "loop limit exceeded") == 0);
    assert(strcmp(ir_interpreter_status_string(IR_INTERPRETER_RECURSION_LIMIT), "recursion limit exceeded") == 0);
    assert(ir_interpreter_status_string((IrInterpreterStatus)999) != NULL);
}
static void test_math_overflow_errors(void){
    check_status("pow(10, 400)", IR_INTERPRETER_RUNTIME_ERROR);
    check_status("{ let x = 1e308; x * 10 }", IR_INTERPRETER_RUNTIME_ERROR);
}
static void test_nested_call_arguments(void){
    check_both("{ fn sub(a, b) { return a - b } fn identity(x) { return x } sub(identity(20), identity(2)) }", 18);
}
static void test_deep_recursion_below_limit(void){
    check_ir("{ fn down(n) { if (n == 0) { return 0 } return down(n - 1) } down(100) }", 0);
}
static void test_large_loop_below_step_limit(void){
    check_both("{ let i = 0; while (i < 10000) { i = i + 1 } i }", 10000);
}
static void test_manual_loop_execution(void){
    IrModule *module = manual_module(17);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 1; ins[1].constant_value = 0.0;
    ins[2].op = IR_DECLARE; ins[2].name = malloc(2); assert(ins[2].name != NULL); memcpy(ins[2].name, "i", 2); ins[2].source1 = 1; ins[2].variable_id = 0;
    ins[3].op = IR_LABEL; ins[3].label = 0;
    ins[4].op = IR_LOAD; ins[4].destination = 2; ins[4].name = malloc(2); assert(ins[4].name != NULL); memcpy(ins[4].name, "i", 2);
    ins[5].op = IR_CONST; ins[5].destination = 3; ins[5].constant_value = 1.0;
    ins[6].op = IR_CONST; ins[6].destination = 4; ins[6].constant_value = 3.0;
    ins[7].op = IR_BINARY; ins[7].destination = 5; ins[7].source1 = 2; ins[7].source2 = 4; ins[7].binary_op = BINARY_LT;
    ins[8].op = IR_BRANCH; ins[8].source1 = 5; ins[8].label = 1;
    ins[9].op = IR_JUMP; ins[9].label = 2;
    ins[10].op = IR_LABEL; ins[10].label = 1;
    ins[11].op = IR_BINARY; ins[11].destination = 6; ins[11].source1 = 2; ins[11].source2 = 3; ins[11].binary_op = BINARY_ADD;
    ins[12].op = IR_STORE; ins[12].name = malloc(2); assert(ins[12].name != NULL); memcpy(ins[12].name, "i", 2); ins[12].source1 = 6;
    ins[13].op = IR_JUMP; ins[13].label = 0;
    ins[14].op = IR_LABEL; ins[14].label = 2;
    ins[15].op = IR_LOAD; ins[15].destination = 7; ins[15].name = malloc(2); assert(ins[15].name != NULL); memcpy(ins[15].name, "i", 2);
    ins[16].op = IR_RETURN; ins[16].source1 = 7;
    double result = 0.0;
    IrInterpreterStatus status = ir_interpret(module, &result);
    assert(status == IR_INTERPRETER_OK);
    assert(result == 3.0);
    ir_module_free(module);
}
static void test_duplicate_functions_invalid_ir(void){
    IrModule *module = manual_module(2);
    module->functions[0].instructions[1].op = IR_RETURN;
    module->functions[0].instructions[1].source1 = 0;
    IrFunction *functions = calloc(2, sizeof(*functions));
    assert(functions != NULL);
    functions[0] = module->functions[0];
    functions[1].name = malloc(5);
    assert(functions[1].name != NULL);
    memcpy(functions[1].name, "main", 5);
    functions[1].instructions = calloc(2, sizeof(IrInstruction));
    assert(functions[1].instructions != NULL);
    functions[1].instruction_count = 2;
    functions[1].instructions[0].op = IR_CONST;
    functions[1].instructions[1].op = IR_RETURN;
    free(module->functions);
    module->functions = functions;
    module->function_count = 2;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_INVALID_IR);
    ir_module_free(module);
}
static void test_missing_main_function(void){
    IrModule *module = manual_module(2);
    module->functions[0].instructions[1].op = IR_RETURN;
    module->functions[0].instructions[1].source1 = 0;
    free(module->functions[0].name);
    module->functions[0].name = malloc(6);
    assert(module->functions[0].name != NULL);
    memcpy(module->functions[0].name, "other", 6);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_UNDEFINED_FUNCTION);
    ir_module_free(module);
}
static void test_builtin_shadows_user_function(void){
    check_both("{ fn sin(x) { return 99 } sin(0) }", 0);
}
static void test_power_forms_execute(void){
    check_both("{ 2 ^ 10 }", 1024);
    check_both("pow(2, 10)", 1024);
}
static void test_nested_error_propagation(void){
    check_status("{ fn inner() { return 1 / 0 } fn outer() { return inner() } outer() }", IR_INTERPRETER_RUNTIME_ERROR);
}
static void test_loop_limit_repeated(void){
    Stmt *stmt = parse_stmt("while (true) { }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_LOOP_LIMIT);
    assert(ir_interpret(module, &result) == IR_INTERPRETER_LOOP_LIMIT);
    ir_module_free(module);
    stmt_free(stmt);
}
static void test_interpret_without_ast(void){
    Stmt *stmt = parse_stmt("{ let x = 6; x * 7 }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 42.0);
    ir_module_free(module);
}
static void test_gcd_both_engines(void){
    check_both("{ fn gcd(a, b) { while (a != b) { if (a > b) { a = a - b } else { b = b - a } } return a } gcd(12, 18) }", 6);
}
static void test_manual_branch_execution(void){
    IrModule *module = manual_module(8);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 1; ins[1].constant_value = 1.0;
    ins[2].op = IR_BRANCH; ins[2].source1 = 1; ins[2].label = 0;
    ins[3].op = IR_CONST; ins[3].destination = 2; ins[3].constant_value = 0.0;
    ins[4].op = IR_RETURN; ins[4].source1 = 2;
    ins[5].op = IR_LABEL; ins[5].label = 0;
    ins[6].op = IR_CONST; ins[6].destination = 2; ins[6].constant_value = 42.0;
    ins[7].op = IR_RETURN; ins[7].source1 = 2;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 42.0);
    ir_module_free(module);
}
static void test_fractional_arithmetic_both(void){
    check_both("{ let x = 2.5; x * 4 + 0.5 }", 10.5);
}
static void test_caller_frame_preserved(void){
    check_both("{ fn helper(x) { return x * 2 } fn f(x) { let y = helper(x); return x + y } f(10) }", 30);
}
static void test_else_if_execution(void){
    check_both("{ fn classify(x) { if (x > 20) { return 3 } else if (x > 10) { return 2 } else { return 1 } } classify(15) }", 2);
}
static void test_while_if_execution(void){
    check_both("{ let i = 0; let total = 0; while (i < 6) { if (i == 0 || i == 2 || i == 4) { total = total + 1 } i = i + 1 } total }", 3);
}
static void test_null_result_pointer(void){
    Stmt *stmt = parse_stmt("42");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    assert(ir_interpret(module, NULL) == IR_INTERPRETER_INVALID_MODULE);
    ir_module_free(module);
}
static void test_undefined_variable_in_function(void){
    check_lower_invalid("{ fn f() { return missing } f() }");
}
static void test_nested_shadowing_execution(void){
    check_both("{ let x = 1; { let x = 2; { let x = 3 }; x } }", 2);
}
static void test_assignment_to_outer_execution(void){
    check_both("{ let x = 1; { x = 5 } x }", 5);
}
static void test_independent_declarations_execution(void){
    check_both("{ let x = 1; { let x = 2; x = 3 }; x }", 1);
}
static void test_function_locals_isolated(void){
    check_both("{ let x = 1; fn f() { let x = 99; return x } f(); x }", 1);
}
static void test_parameter_shadowed_in_block(void){
    check_both("{ fn f(x) { { let x = 99 }; return x } f(7) }", 7);
}
static void test_recursive_parameter_independence(void){
    check_both("{ fn sum(n) { if (n == 0) { return 0 } return n + sum(n - 1) } sum(20) }", 210);
}
static void test_invalid_assignment_pipeline(void){
    Stmt *stmt = parse_stmt("y = 10");
    assert(semantic_analyze(stmt) == SEMANTIC_INVALID_ASSIGNMENT);
    stmt_free(stmt);
    check_lower_invalid("y = 10");
}
static void test_sibling_block_variables(void){
    check_both("{ let total = 0; { let x = 10; total = total + x } { let x = 20; total = total + x } total }", 30);
}
static void test_assign_to_parameter_in_block(void){
    check_both("{ fn f(x) { { x = x + 1 } return x } f(41) }", 42);
}
static void test_loop_local_after_loop_lower_fails(void){
    check_lower_invalid("{ let i = 0; while (i < 1) { let t = 5; i = i + 1 } t }");
}
static void test_sparse_variable_execution(void){
    IrModule *module = manual_module(5);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 1; ins[1].constant_value = 42.0;
    ins[2].op = IR_DECLARE; ins[2].variable_id = 99; ins[2].source1 = 1;
    ins[2].name = malloc(2); assert(ins[2].name != NULL); memcpy(ins[2].name, "x", 2);
    ins[3].op = IR_LOAD; ins[3].destination = 2; ins[3].variable_id = 99;
    ins[3].name = malloc(2); assert(ins[3].name != NULL); memcpy(ins[3].name, "x", 2);
    ins[4].op = IR_RETURN; ins[4].source1 = 2;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 42.0);
    ir_module_free(module);
}
static void test_store_undeclared_manual_invalid(void){
    IrModule *module = manual_module(3);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_STORE; ins[1].variable_id = 4; ins[1].source1 = 0;
    ins[1].name = malloc(2); assert(ins[1].name != NULL); memcpy(ins[1].name, "x", 2);
    ins[2].op = IR_RETURN; ins[2].source1 = 0;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_INVALID_IR);
    ir_module_free(module);
}
static void test_shadow_initializer_uses_outer(void){
    check_both("{ let x = 10; { let x = x + 1; x } }", 11);
}
static void test_full_pipeline_shadowing(void){
    Stmt *stmt = parse_stmt("{ let x = 1; { let x = 2; x = 3 }; x }");
    assert(semantic_analyze(stmt) == SEMANTIC_OK);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 1.0);
    ir_module_free(module);
    stmt_free(stmt);
}
static void test_deep_shadowing_execution(void){
    char source[2048];
    strcpy(source, "");
    for (int i = 0; i < 20; i++){
        char part[64];
        snprintf(part, sizeof(part), "{ let x = %d; ", i);
        strcat(source, part);
    }
    strcat(source, "x");
    for (int i = 0; i < 20; i++)
        strcat(source, " }");
    check_both(source, 19);
}
static void test_recursive_locals_independent(void){
    check_both("{ fn fact(n) { let r = 1; if (n > 1) { r = n * fact(n - 1) } return r } fact(6) }", 720);
}
static void test_shadow_assign_preserves_parameter(void){
    check_both("{ fn f(x) { { let x = 99; x = 100 }; return x } f(7) }", 7);
}
static void test_manual_shadow_slots(void){
    IrModule *module = manual_module(7);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 1; ins[1].constant_value = 1.0;
    ins[2].op = IR_DECLARE; ins[2].variable_id = 0; ins[2].source1 = 1;
    ins[2].name = malloc(2); assert(ins[2].name != NULL); memcpy(ins[2].name, "x", 2);
    ins[3].op = IR_CONST; ins[3].destination = 2; ins[3].constant_value = 2.0;
    ins[4].op = IR_DECLARE; ins[4].variable_id = 1; ins[4].source1 = 2;
    ins[4].name = malloc(2); assert(ins[4].name != NULL); memcpy(ins[4].name, "x", 2);
    ins[5].op = IR_LOAD; ins[5].destination = 3; ins[5].variable_id = 0;
    ins[5].name = malloc(2); assert(ins[5].name != NULL); memcpy(ins[5].name, "x", 2);
    ins[6].op = IR_RETURN; ins[6].source1 = 3;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 1.0);
    ir_module_free(module);
}
static void test_parameter_ids_independent_per_function(void){
    check_both("{ fn f(x) { return x + 1 } fn g(x) { return x + 100 } f(1) + g(1) }", 103);
}
static void test_nested_function_execution(void){
    check_both("{ fn outer(a) { let b = a; fn inner(c) { return c } return inner(b) } outer(42) }", 42);
}
static void test_loop_local_assignment_execution(void){
    check_both("{ let i = 0; while (i < 1) { let t = 5; t = t + 1; i = t } i }", 6);
}
static void test_relet_execution(void){
    check_both("{ let x = 1; let x = 2; x }", 2);
}
static void test_inner_assignment_preserves_outer(void){
    check_both("{ let x = 1; { let x = 2; x = 3 }; x }", 1);
}
static void test_function_shadowing_execution(void){
    check_both("{ fn value() = 1; let r = 0; { fn value() = 2; r = value() }; r * 10 + value() }", 21);
}
static void test_inner_calls_outer_function(void){
    check_both("{ fn helper(x) { return x + 1 } fn outer() { fn inner() { return helper(41) } return inner() } outer() }", 42);
}
static void test_sibling_same_name_functions(void){
    check_both("{ let total = 0; { fn value() = 10; total = total + value() } { fn value() = 20; total = total + value() } total }", 30);
}
static void test_nested_recursion_shadowing(void){
    check_both("{ fn f(n) { return 99 } let r = 0; { fn f(n) { if (n == 0) { return 0 } return f(n - 1) + 1 } r = f(3) } r * 1000 + f(0) }", 3099);
}
static void test_mutual_recursion_execution(void){
    check_both("{ fn even(n) { if (n == 0) { return true } return odd(n - 1) } fn odd(n) { if (n == 0) { return false } return even(n - 1) } even(10) }", 1);
}
static void test_debug_names_do_not_affect_calls(void){
    Stmt *stmt = parse_stmt("{ fn value() = 1; let r = 0; { fn value() = 2; r = value() }; r * 10 + value() }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    for (size_t i = 0; i < module->function_count; i++){
        if (strcmp(module->functions[i].name, "value") == 0){
            char *renamed = malloc(8);
            assert(renamed != NULL);
            memcpy(renamed, "renamed", 8);
            free(module->functions[i].name);
            module->functions[i].name = renamed;
        }
    }
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 21.0);
    ir_module_free(module);
}
static void test_manual_builtin_execution(void){
    IrModule *module = manual_module(4);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CONST; ins[1].destination = 1; ins[1].constant_value = 0.0;
    ins[2].op = IR_CALL; ins[2].destination = 2; ins[2].function_id = -1;
    ins[2].name = malloc(4); assert(ins[2].name != NULL); memcpy(ins[2].name, "sin", 4);
    ins[2].arguments = calloc(1, sizeof(int)); assert(ins[2].arguments != NULL);
    ins[2].arguments[0] = 1;
    ins[2].argument_count = 1;
    ins[3].op = IR_RETURN; ins[3].source1 = 2;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 0.0);
    ir_module_free(module);
}
static void test_user_call_id_overrides_debug_name(void){
    Stmt *stmt = parse_stmt("{ fn value() = 1; let r = 0; { fn value() = 2; r = value() }; r * 10 + value() }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    for (size_t i = 0; i < module->function_count; i++){
        if (strcmp(module->functions[i].name, "value") == 0){
            char *renamed = malloc(4);
            assert(renamed != NULL);
            memcpy(renamed, "sin", 4);
            free(module->functions[i].name);
            module->functions[i].name = renamed;
        }
    }
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 21.0);
    ir_module_free(module);
}
static void test_manual_missing_call_target(void){
    IrModule *module = manual_module(3);
    IrInstruction *ins = module->functions[0].instructions;
    ins[1].op = IR_CALL; ins[1].destination = 1; ins[1].function_id = 99;
    ins[1].name = malloc(8); assert(ins[1].name != NULL); memcpy(ins[1].name, "missing", 8);
    ins[2].op = IR_RETURN; ins[2].source1 = 1;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_INVALID_IR);
    ir_module_free(module);
}
static void test_function_defined_in_loop(void){
    check_both("{ let total = 0; let i = 0; while (i < 2) { fn pick() { return 10 } total = total + pick(); i = i + 1 } total }", 20);
}
static void test_function_in_if_branch(void){
    check_both("{ fn value() = 1; let r = 0; if (true) { fn value() = 2; r = value() } r * 10 + value() }", 21);
}
static void test_full_pipeline_function_shadowing(void){
    Stmt *stmt = parse_stmt("{ fn value() = 1; let r = 0; { fn value() = 2; r = value() }; r * 10 + value() }");
    assert(semantic_analyze(stmt) == SEMANTIC_OK);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 21.0);
    ir_module_free(module);
    stmt_free(stmt);
}
static void test_function_order_does_not_matter(void){
    Stmt *stmt = parse_stmt("{ fn f() { return 42 } f() }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    IrFunction tmp = module->functions[0];
    module->functions[0] = module->functions[1];
    module->functions[1] = tmp;
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 42.0);
    ir_module_free(module);
}
static void test_sibling_functions_execution(void){
    check_both("{ fn a() { fn inner() { return 1 } return inner() } fn b() { return 2 } a() + b() }", 3);
}
static void test_function_redefinition_execution(void){
    check_both("{ fn f() = 1; fn f() = 2; f() }", 2);
}
static void test_function_after_branch_lower_fails(void){
    check_lower_invalid("{ if (true) { fn f() = 1 }; f() }");
}
static void test_sparse_function_id_execution(void){
    Stmt *stmt = parse_stmt("{ fn value() = 7; value() }");
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    module->functions[1].id = 42;
    for (size_t i = 0; i < module->functions[0].instruction_count; i++){
        if (module->functions[0].instructions[i].op == IR_CALL)
            module->functions[0].instructions[i].function_id = 42;
    }
    double result = 0.0;
    assert(ir_interpret(module, &result) == IR_INTERPRETER_OK && result == 7.0);
    ir_module_free(module);
}
static void test_forward_call_matches_evaluator(void){
    check_both("{ let r = f(); fn f() { return 7 } r }", 7);
}
static void test_function_shadow_in_else(void){
    check_both("{ fn value() = 1; let r = 0; if (false) { r = 9 } else { fn value() = 2; r = value() } r * 10 + value() }", 21);
}
static void test_triple_function_shadowing(void){
    check_both("{ fn value() = 1; let r = 0; { fn value() = 2; { fn value() = 3; r = value() } r = r * 10 + value() }; r * 10 + value() }", 321);
}
static void test_function_shadow_in_loop(void){
    check_both("{ fn value() = 1; let total = 0; let i = 0; while (i < 2) { { fn value() = 10; total = total + value() } i = i + 1 } total * 10 + value() }", 201);
}
static void test_two_level_nested_calls(void){
    check_both("{ fn leaf() { return 40 } fn mid() { fn inner() { return leaf() } return inner() } mid() + 2 }", 42);
}
static void test_closure_param_capture_execution(void){
    check_both("{ fn outer(x) { fn inner() { return x } return inner() } outer(1) }", 1);
}
static void test_call_between_redefinitions(void){
    check_both("{ fn f() = 1; let a = f(); fn f() = 2; a * 10 + f() }", 22);
}
static void test_mutual_call_before_declarations(void){
    check_both("{ let r = even(2); fn even(n) { if (n == 0) { return true } return odd(n - 1) } fn odd(n) { if (n == 0) { return false } return even(n - 1) } r }", 1);
}
static void test_forward_call_in_function_body(void){
    check_both("{ fn outer() { let r = inner(); fn inner() { return 9 } return r } outer() }", 9);
}
static void test_closure_modify_captured(void){
    check_both("{ let c = 0; fn inc() { c = c + 1; return c } inc(); inc(); c }", 2);
}
static void test_two_closures_share_binding(void){
    check_both("{ let c = 0; fn inc() { c = c + 1; return c } fn get() { return c } inc(); inc(); get() }", 2);
}
static void test_three_level_capture(void){
    check_both("{ let v = 40; fn mid() { fn inner() { return v + 2 } return inner() } mid() }", 42);
}
static void test_shadowed_capture_binding(void){
    check_both("{ let x = 1; fn read_outer() { return x } let r = 0; { let x = 2; fn read_inner() { return x } r = read_inner() * 10 + read_outer() } r }", 21);
}
static void test_recursive_nested_capture(void){
    check_both("{ fn outer(n) { fn down(k) { if (k == 0) { return n } return down(k - 1) } return down(3) } outer(42) }", 42);
}
static void test_repeated_closure_instances(void){
    check_both("{ fn make() { let c = 0; fn inc() { c = c + 1; return c } inc(); inc(); return inc() } make() * 10 + make() }", 33);
}
int main(void){
    test_constants_and_arithmetic();
    test_unary_comparison_logical();
    test_load_store_assignment();
    test_if_else_execution();
    test_while_execution();
    test_short_circuit_execution();
    test_function_execution();
    test_recursive_execution();
    test_builtin_execution();
    test_runtime_errors();
    test_infinite_loop_limit();
    test_recursion_limit();
    test_invalid_ir_rejected();
    test_manual_invalid_ir();
    test_sparse_temporary_execution();
    test_independent_call_frames();
    test_result_slot_if_regressions();
    test_result_slot_while_regressions();
    test_empty_and_explicit_control_returns();
    test_shadowing_matches_evaluator();
    test_closure_execution();
    test_store_creates_variable();
    test_repeated_interpretation_deterministic();
    test_error_cleanup_and_reuse();
    test_status_strings();
    test_math_overflow_errors();
    test_nested_call_arguments();
    test_deep_recursion_below_limit();
    test_large_loop_below_step_limit();
    test_manual_loop_execution();
    test_duplicate_functions_invalid_ir();
    test_missing_main_function();
    test_builtin_shadows_user_function();
    test_power_forms_execute();
    test_nested_error_propagation();
    test_loop_limit_repeated();
    test_interpret_without_ast();
    test_gcd_both_engines();
    test_manual_branch_execution();
    test_fractional_arithmetic_both();
    test_caller_frame_preserved();
    test_else_if_execution();
    test_while_if_execution();
    test_null_result_pointer();
    test_undefined_variable_in_function();
    test_function_shadowing_execution();
    test_inner_calls_outer_function();
    test_sibling_same_name_functions();
    test_nested_recursion_shadowing();
    test_mutual_recursion_execution();
    test_debug_names_do_not_affect_calls();
    test_manual_builtin_execution();
    test_user_call_id_overrides_debug_name();
    test_manual_missing_call_target();
    test_function_defined_in_loop();
    test_function_in_if_branch();
    test_full_pipeline_function_shadowing();
    test_function_order_does_not_matter();
    test_sibling_functions_execution();
    test_function_redefinition_execution();
    test_function_after_branch_lower_fails();
    test_sparse_function_id_execution();
    test_forward_call_matches_evaluator();
    test_call_between_redefinitions();
    test_mutual_call_before_declarations();
    test_forward_call_in_function_body();
    test_function_shadow_in_else();
    test_triple_function_shadowing();
    test_function_shadow_in_loop();
    test_two_level_nested_calls();
    test_closure_param_capture_execution();
    test_closure_modify_captured();
    test_two_closures_share_binding();
    test_three_level_capture();
    test_shadowed_capture_binding();
    test_recursive_nested_capture();
    test_repeated_closure_instances();
    test_nested_shadowing_execution();
    test_assignment_to_outer_execution();
    test_independent_declarations_execution();
    test_function_locals_isolated();
    test_parameter_shadowed_in_block();
    test_recursive_parameter_independence();
    test_invalid_assignment_pipeline();
    test_sibling_block_variables();
    test_assign_to_parameter_in_block();
    test_loop_local_after_loop_lower_fails();
    test_sparse_variable_execution();
    test_store_undeclared_manual_invalid();
    test_shadow_initializer_uses_outer();
    test_full_pipeline_shadowing();
    test_deep_shadowing_execution();
    test_recursive_locals_independent();
    test_shadow_assign_preserves_parameter();
    test_manual_shadow_slots();
    test_parameter_ids_independent_per_function();
    test_nested_function_execution();
    test_loop_local_assignment_execution();
    test_relet_execution();
    test_inner_assignment_preserves_outer();
    puts("ir interpreter tests passed");
    return 0;
}
