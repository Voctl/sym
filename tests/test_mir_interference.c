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
#include "mir_interference.h"
#include "mir_liveness.h"
#include "mir_lower.h"
#include "mir_validate.h"
static char *xstrdup(const char *text){
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    assert(copy != NULL);
    memcpy(copy, text, length + 1);
    return copy;
}
static MirModule *hand_module(size_t function_count){
    MirModule *module = calloc(1, sizeof(*module));
    assert(module != NULL);
    if (function_count){
        module->functions = calloc(function_count, sizeof(*module->functions));
        assert(module->functions != NULL);
        module->function_count = function_count;
    }
    return module;
}
static MirFunction *hand_function(MirModule *module, size_t index, const char *name, MirValueKind return_kind){
    MirFunction *function = &module->functions[index];
    function->id = (int)index;
    function->lexical_parent_id = -1;
    function->name = xstrdup(name);
    function->return_kind = return_kind;
    return function;
}
static MirBasicBlock *hand_block(MirFunction *function, size_t instruction_count){
    MirBasicBlock *blocks = realloc(function->blocks, (function->block_count + 1) * sizeof(*blocks));
    assert(blocks != NULL);
    function->blocks = blocks;
    MirBasicBlock *block = &blocks[function->block_count];
    memset(block, 0, sizeof(*block));
    block->id = (int)function->block_count;
    block->instructions = calloc(instruction_count, sizeof(*block->instructions));
    assert(block->instructions != NULL);
    block->instruction_count = instruction_count;
    for (size_t i = 0; i < instruction_count; i++){
        MirInstruction *instruction = &block->instructions[i];
        instruction->destination = -1;
        instruction->source1 = -1;
        instruction->source2 = -1;
        instruction->slot_id = -1;
        instruction->label_id = -1;
        instruction->function_id = -1;
        instruction->kind = MIR_VALUE_FLOAT;
        instruction->line = 1;
        instruction->column = 1;
    }
    function->block_count++;
    return block;
}
static void hand_instr(MirBasicBlock *block, size_t index, MirOp op, int destination, int source1, int source2){
    MirInstruction *instruction = &block->instructions[index];
    instruction->op = op;
    instruction->destination = destination;
    instruction->source1 = source1;
    instruction->source2 = source2;
}
static void hand_finalize(MirFunction *function){
    size_t position = 0;
    for (size_t b = 0; b < function->block_count; b++){
        MirBasicBlock *block = &function->blocks[b];
        block->start_index = position;
        position += block->instruction_count;
        block->end_index = position;
        const MirInstruction *terminator = &block->instructions[block->instruction_count - 1];
        block->has_return = terminator->op == MIR_RETURN;
        int successors[2];
        size_t count = 0;
        if (terminator->op == MIR_JUMP){
            successors[count++] = terminator->label_id;
        } else if (terminator->op == MIR_BRANCH){
            successors[count++] = terminator->label_id;
            if ((int)b + 1 != terminator->label_id)
                successors[count++] = (int)b + 1;
        }
        if (count){
            block->successor_ids = malloc(count * sizeof(*block->successor_ids));
            assert(block->successor_ids != NULL);
            memcpy(block->successor_ids, successors, count * sizeof(*successors));
            block->successor_count = count;
        }
    }
    for (size_t b = 0; b < function->block_count; b++){
        MirBasicBlock *block = &function->blocks[b];
        for (size_t s = 0; s < block->successor_count; s++){
            int target = block->successor_ids[s];
            MirBasicBlock *target_block = &function->blocks[target];
            int *next = realloc(target_block->predecessor_ids, (target_block->predecessor_count + 1) * sizeof(*next));
            assert(next != NULL);
            target_block->predecessor_ids = next;
            target_block->predecessor_ids[target_block->predecessor_count++] = (int)b;
        }
    }
    if (function->block_count){
        size_t *stack = malloc(function->block_count * sizeof(*stack));
        assert(stack != NULL);
        size_t depth = 0;
        stack[depth++] = 0;
        function->blocks[0].reachable = 1;
        while (depth){
            size_t current = stack[--depth];
            MirBasicBlock *block = &function->blocks[current];
            for (size_t s = 0; s < block->successor_count; s++){
                size_t target = (size_t)block->successor_ids[s];
                if (!function->blocks[target].reachable){
                    function->blocks[target].reachable = 1;
                    stack[depth++] = target;
                }
            }
        }
        free(stack);
    }
}
static MirInterference *build_ok(const MirModule *module){
    assert(mir_validate(module) == MIR_VALID_OK);
    MirInterference *graph = NULL;
    assert(mir_interference_build(module, &graph) == MIR_INTERFERE_OK);
    assert(graph != NULL);
    return graph;
}
static int move_has(const MirFunctionInterference *function, int destination, int source){
    for (size_t i = 0; i < function->move_count; i++){
        if (function->moves[i].destination == destination && function->moves[i].source == source)
            return 1;
    }
    return 0;
}
static void test_straightline_edges(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *block = hand_block(function, 6);
    hand_instr(block, 0, MIR_CONST_INT, 0, -1, -1);
    block->instructions[0].int_value = 10;
    hand_instr(block, 1, MIR_CONST_INT, 1, -1, -1);
    block->instructions[1].int_value = 20;
    hand_instr(block, 2, MIR_ADD, 2, 0, 1);
    block->instructions[2].kind = MIR_VALUE_INT;
    hand_instr(block, 3, MIR_MUL, 3, 2, 0);
    block->instructions[3].kind = MIR_VALUE_INT;
    hand_instr(block, 4, MIR_CONST_INT, 4, -1, -1);
    block->instructions[4].int_value = 99;
    hand_instr(block, 5, MIR_RETURN, -1, 3, -1);
    hand_finalize(function);
    MirInterference *graph = build_ok(module);
    const MirFunctionInterference *fl = &graph->functions[0];
    assert(fl->function_id == 0 && fl->node_count == 5);
    assert(fl->edge_count == 3);
    assert(mir_interference_has_edge(fl, 0, 1) == 1);
    assert(mir_interference_has_edge(fl, 1, 0) == 1);
    assert(mir_interference_has_edge(fl, 0, 2) == 1);
    assert(mir_interference_has_edge(fl, 3, 4) == 1);
    assert(mir_interference_has_edge(fl, 1, 2) == 0);
    assert(mir_interference_has_edge(fl, 1, 3) == 0);
    assert(mir_interference_has_edge(fl, 0, 3) == 0);
    assert(mir_interference_has_edge(fl, 2, 3) == 0);
    assert(mir_interference_has_edge(fl, 2, 4) == 0);
    assert(mir_interference_has_edge(fl, 0, 0) == 0);
    assert(mir_interference_degree(fl, 0) == 2);
    assert(mir_interference_degree(fl, 1) == 1);
    assert(mir_interference_degree(fl, 2) == 1);
    assert(mir_interference_degree(fl, 3) == 1);
    assert(mir_interference_degree(fl, 4) == 1);
    assert(fl->move_count == 0);
    assert(mir_interference_has_edge(fl, 99, 0) == -1);
    assert(mir_interference_degree(fl, 99) == -1);
    mir_interference_free(graph);
    mir_module_free(module);
}
static void test_mov_preference_not_edge(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *block = hand_block(function, 4);
    hand_instr(block, 0, MIR_CONST_INT, 0, -1, -1);
    block->instructions[0].int_value = 10;
    hand_instr(block, 1, MIR_MOV, 1, 0, -1);
    hand_instr(block, 2, MIR_ADD, 2, 1, 0);
    block->instructions[2].kind = MIR_VALUE_INT;
    hand_instr(block, 3, MIR_RETURN, -1, 2, -1);
    hand_finalize(function);
    MirInterference *graph = build_ok(module);
    const MirFunctionInterference *fl = &graph->functions[0];
    assert(fl->edge_count == 0);
    assert(mir_interference_has_edge(fl, 0, 1) == 0);
    assert(fl->move_count == 1);
    assert(move_has(fl, 1, 0));
    assert(mir_interference_degree(fl, 0) == 0);
    mir_interference_free(graph);
    mir_module_free(module);
}
static void test_branch_merge_edges(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *b0 = hand_block(function, 3);
    hand_instr(b0, 0, MIR_CONST_INT, 0, -1, -1);
    b0->instructions[0].int_value = 1;
    hand_instr(b0, 1, MIR_CONST_INT, 1, -1, -1);
    b0->instructions[1].int_value = 9;
    hand_instr(b0, 2, MIR_BRANCH, -1, 0, -1);
    b0->instructions[2].label_id = 2;
    MirBasicBlock *b1 = hand_block(function, 2);
    hand_instr(b1, 0, MIR_ADD, 1, 1, 0);
    b1->instructions[0].kind = MIR_VALUE_INT;
    hand_instr(b1, 1, MIR_JUMP, -1, -1, -1);
    b1->instructions[1].label_id = 3;
    MirBasicBlock *b2 = hand_block(function, 2);
    hand_instr(b2, 0, MIR_MUL, 1, 1, 0);
    b2->instructions[0].kind = MIR_VALUE_INT;
    hand_instr(b2, 1, MIR_JUMP, -1, -1, -1);
    b2->instructions[1].label_id = 3;
    MirBasicBlock *b3 = hand_block(function, 1);
    hand_instr(b3, 0, MIR_RETURN, -1, 1, -1);
    hand_finalize(function);
    MirInterference *graph = build_ok(module);
    const MirFunctionInterference *fl = &graph->functions[0];
    assert(fl->node_count == 2);
    assert(fl->edge_count == 1);
    assert(mir_interference_has_edge(fl, 0, 1) == 1);
    assert(mir_interference_degree(fl, 0) == 1);
    assert(mir_interference_degree(fl, 1) == 1);
    mir_interference_free(graph);
    mir_module_free(module);
}
static void test_loop_edges(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *b0 = hand_block(function, 3);
    hand_instr(b0, 0, MIR_CONST_INT, 0, -1, -1);
    hand_instr(b0, 1, MIR_CONST_INT, 1, -1, -1);
    b0->instructions[1].int_value = 3;
    hand_instr(b0, 2, MIR_JUMP, -1, -1, -1);
    b0->instructions[2].label_id = 1;
    MirBasicBlock *b1 = hand_block(function, 2);
    hand_instr(b1, 0, MIR_CMP, 2, 0, 1);
    b1->instructions[0].binary_op = BINARY_LT;
    b1->instructions[0].kind = MIR_VALUE_INT;
    hand_instr(b1, 1, MIR_BRANCH, -1, 2, -1);
    b1->instructions[1].label_id = 3;
    MirBasicBlock *b2 = hand_block(function, 1);
    hand_instr(b2, 0, MIR_RETURN, -1, 0, -1);
    MirBasicBlock *b3 = hand_block(function, 3);
    hand_instr(b3, 0, MIR_CONST_INT, 3, -1, -1);
    b3->instructions[0].int_value = 1;
    hand_instr(b3, 1, MIR_ADD, 0, 0, 3);
    b3->instructions[1].kind = MIR_VALUE_INT;
    hand_instr(b3, 2, MIR_JUMP, -1, -1, -1);
    b3->instructions[2].label_id = 1;
    hand_finalize(function);
    MirInterference *graph = build_ok(module);
    const MirFunctionInterference *fl = &graph->functions[0];
    assert(fl->node_count == 4);
    assert(fl->edge_count == 5);
    assert(mir_interference_has_edge(fl, 0, 1) == 1);
    assert(mir_interference_has_edge(fl, 0, 2) == 1);
    assert(mir_interference_has_edge(fl, 1, 2) == 1);
    assert(mir_interference_has_edge(fl, 0, 3) == 1);
    assert(mir_interference_has_edge(fl, 1, 3) == 1);
    assert(mir_interference_has_edge(fl, 2, 3) == 0);
    assert(mir_interference_degree(fl, 0) == 3);
    assert(mir_interference_degree(fl, 1) == 3);
    assert(mir_interference_degree(fl, 2) == 2);
    assert(mir_interference_degree(fl, 3) == 2);
    mir_interference_free(graph);
    mir_module_free(module);
}
static void test_unreachable_block_has_no_edges(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *b0 = hand_block(function, 2);
    hand_instr(b0, 0, MIR_CONST_INT, 0, -1, -1);
    b0->instructions[0].int_value = 1;
    hand_instr(b0, 1, MIR_RETURN, -1, 0, -1);
    MirBasicBlock *b1 = hand_block(function, 2);
    hand_instr(b1, 0, MIR_CONST_INT, 1, -1, -1);
    b1->instructions[0].int_value = 2;
    hand_instr(b1, 1, MIR_JUMP, -1, -1, -1);
    b1->instructions[1].label_id = 0;
    hand_finalize(function);
    MirInterference *graph = build_ok(module);
    const MirFunctionInterference *fl = &graph->functions[0];
    assert(fl->node_count == 2);
    assert(fl->edge_count == 0);
    assert(mir_interference_degree(fl, 1) == 0);
    assert(mir_interference_has_edge(fl, 0, 1) == 0);
    mir_interference_free(graph);
    mir_module_free(module);
}
static MirModule *lower_mir(const char *source){
    Lexer lexer;
    Parser parser;
    lexer_init(&lexer, source);
    parser_init(&parser, &lexer);
    Stmt *stmt = parser_parse_statement(&parser);
    assert(stmt != NULL);
    assert(parser.current.kind == TOKEN_EOF);
    IrModule *module = NULL;
    assert(ir_lower_statement(stmt, &module) == IR_LOWER_OK);
    stmt_free(stmt);
    MirModule *mir = NULL;
    assert(mir_lower(module, &mir) == MIR_LOWER_OK);
    ir_module_free(module);
    return mir;
}
static size_t mir_function_index(const MirModule *module, const char *name){
    for (size_t i = 0; i < module->function_count; i++){
        if (strcmp(module->functions[i].name, name) == 0)
            return i;
    }
    assert(0);
    return 0;
}
static void test_parameters_interfere_at_entry(void){
    MirModule *mir = lower_mir("{ fn add(a, b) { return a + b } add(1, 2) }");
    size_t add_index = mir_function_index(mir, "add");
    MirInterference *graph = build_ok(mir);
    const MirFunctionInterference *add = &graph->functions[add_index];
    int pa = mir->functions[add_index].parameters[0].vreg;
    int pb = mir->functions[add_index].parameters[1].vreg;
    assert(mir_interference_has_edge(add, pa, pb) == 1);
    assert(mir_interference_degree(add, pa) >= 1);
    assert(mir_interference_degree(add, pb) >= 1);
    mir_interference_free(graph);
    mir_module_free(mir);
}
static void test_calls_and_returns(void){
    MirModule *mir = lower_mir("{ fn inc(x) { return x + 1 } let y = inc(41); y }");
    size_t main_index = mir_function_index(mir, "main");
    MirInterference *graph = build_ok(mir);
    const MirFunctionInterference *main_graph = &graph->functions[main_index];
    int saw_call = 0;
    const MirFunction *main_fn = &mir->functions[main_index];
    for (size_t b = 0; b < main_fn->block_count; b++){
        for (size_t i = 0; i < main_fn->blocks[b].instruction_count; i++){
            const MirInstruction *instruction = &main_fn->blocks[b].instructions[i];
            if (instruction->op == MIR_CALL){
                assert(mir_interference_degree(main_graph, instruction->destination) >= 0);
                saw_call = 1;
            }
        }
    }
    assert(saw_call);
    mir_interference_free(graph);
    mir_module_free(mir);
}
static void test_captures_create_no_slot_nodes(void){
    MirModule *mir = lower_mir("{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() }");
    MirLiveness *live = NULL;
    assert(mir_liveness_analyze(mir, &live) == MIR_LIVENESS_OK);
    MirInterference *graph = build_ok(mir);
    assert(graph->function_count == mir->function_count);
    for (size_t i = 0; i < mir->function_count; i++)
        assert(graph->functions[i].node_count == live->functions[i].register_count);
    mir_liveness_free(live);
    mir_interference_free(graph);
    mir_module_free(mir);
}
static void assert_graphs_equal(const MirInterference *a, const MirInterference *b){
    assert(a->function_count == b->function_count);
    for (size_t f = 0; f < a->function_count; f++){
        const MirFunctionInterference *fa = &a->functions[f];
        const MirFunctionInterference *fb = &b->functions[f];
        assert(fa->function_id == fb->function_id);
        assert(fa->node_count == fb->node_count && fa->edge_count == fb->edge_count);
        assert(fa->move_count == fb->move_count);
        for (size_t n = 0; n < fa->node_count; n++){
            assert(fa->nodes[n].vreg == fb->nodes[n].vreg);
            assert(fa->nodes[n].neighbor_count == fb->nodes[n].neighbor_count);
            for (size_t k = 0; k < fa->nodes[n].neighbor_count; k++)
                assert(fa->nodes[n].neighbors[k] == fb->nodes[n].neighbors[k]);
        }
        for (size_t m = 0; m < fa->move_count; m++){
            assert(fa->moves[m].destination == fb->moves[m].destination);
            assert(fa->moves[m].source == fb->moves[m].source);
        }
    }
}
static void test_large_sets_and_determinism(void){
    char source[65536];
    strcpy(source, "{ let x0 = 0; ");
    for (int i = 1; i < 400; i++){
        char part[64];
        snprintf(part, sizeof(part), "let x%d = x%d + 1; ", i, i - 1);
        strcat(source, part);
    }
    strcat(source, "x399 }");
    MirModule *mir = lower_mir(source);
    MirInterference *first = build_ok(mir);
    MirInterference *second = build_ok(mir);
    assert(first->functions[0].node_count > 1000);
    assert(first->functions[0].edge_count > 0);
    assert_graphs_equal(first, second);
    mir_interference_free(first);
    mir_interference_free(second);
    mir_module_free(mir);
}
static void test_invalid_inputs(void){
    MirInterference *out = (MirInterference *)1;
    assert(mir_interference_build(NULL, &out) == MIR_INTERFERE_INVALID_MODULE);
    assert(out == NULL);
    assert(mir_interference_has_edge(NULL, 0, 0) == -1);
    assert(mir_interference_degree(NULL, 0) == -1);
    MirModule *empty = hand_module(0);
    MirInterference *graph = build_ok(empty);
    assert(graph->function_count == 0);
    mir_interference_free(graph);
    mir_module_free(empty);
    MirModule *no_blocks = hand_module(1);
    hand_function(no_blocks, 0, "main", MIR_VALUE_FLOAT);
    out = (MirInterference *)1;
    assert(mir_interference_build(no_blocks, &out) == MIR_INTERFERE_INVALID_MIR);
    assert(out == NULL);
    mir_module_free(no_blocks);
    MirModule *mir = lower_mir("{ let x = 1; x + 1 }");
    MirInstruction *instruction = NULL;
    for (size_t b = 0; b < mir->functions[0].block_count && !instruction; b++){
        for (size_t i = 0; i < mir->functions[0].blocks[b].instruction_count && !instruction; i++){
            if (mir->functions[0].blocks[b].instructions[i].op == MIR_RETURN)
                instruction = &mir->functions[0].blocks[b].instructions[i];
        }
    }
    assert(instruction != NULL);
    instruction->source1 = 9999;
    out = (MirInterference *)1;
    assert(mir_interference_build(mir, &out) == MIR_INTERFERE_INVALID_MIR);
    assert(out == NULL);
    mir_module_free(mir);
    assert(strcmp(mir_interference_status_string(MIR_INTERFERE_INVALID_MIR), "invalid MIR") == 0);
    assert(mir_interference_status_string((MirInterferenceStatus)999) != NULL);
    mir_interference_free(NULL);
}
int main(void){
    test_straightline_edges();
    test_mov_preference_not_edge();
    test_branch_merge_edges();
    test_loop_edges();
    test_unreachable_block_has_no_edges();
    test_parameters_interfere_at_entry();
    test_calls_and_returns();
    test_captures_create_no_slot_nodes();
    test_large_sets_and_determinism();
    test_invalid_inputs();
    puts("mir interference tests passed");
    return 0;
}
