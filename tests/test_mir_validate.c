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
int main(void){
    test_valid_and_null();
    puts("mir validation tests passed");
    return 0;
}
