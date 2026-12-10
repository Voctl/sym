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
static int set_has(const MirRegisterSet *set, int vreg){
    for (size_t i = 0; i < set->register_count; i++){
        if (set->registers[i] == vreg)
            return 1;
    }
    return 0;
}
static void assert_set_eq(const MirRegisterSet *set, const int *expected, size_t count){
    assert(set->register_count == count);
    for (size_t i = 0; i < count; i++)
        assert(set->registers[i] == expected[i]);
}
static const MirRegisterLiveness *reg_of(const MirFunctionLiveness *function, int vreg){
    for (size_t i = 0; i < function->register_count; i++){
        if (function->registers[i].vreg == vreg)
            return &function->registers[i];
    }
    return NULL;
}
static int segment_has(const MirRegisterLiveness *reg, size_t start, size_t end){
    for (size_t i = 0; i < reg->segment_count; i++){
        if (reg->segments[i].start == start && reg->segments[i].end == end)
            return 1;
    }
    return 0;
}
static MirLiveness *analyze_ok(const MirModule *module){
    assert(mir_validate(module) == MIR_VALID_OK);
    MirLiveness *result = NULL;
    assert(mir_liveness_analyze(module, &result) == MIR_LIVENESS_OK);
    assert(result != NULL);
    return result;
}
static void test_straightline_and_dead_definition(void){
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
    MirLiveness *result = analyze_ok(module);
    assert(result->function_count == 1);
    const MirFunctionLiveness *fl = &result->functions[0];
    assert(fl->block_count == 1 && fl->register_count == 5);
    static const int expected_def[] = {0, 1, 2, 3, 4};
    assert_set_eq(&fl->blocks[0].use, NULL, 0);
    assert_set_eq(&fl->blocks[0].def, expected_def, 5);
    assert_set_eq(&fl->blocks[0].live_in, NULL, 0);
    assert_set_eq(&fl->blocks[0].live_out, NULL, 0);
    static const int before_add[] = {0, 1};
    static const int after_mul[] = {3};
    static const int before_return[] = {3};
    assert_set_eq(&fl->blocks[0].instructions[2].live_before, before_add, 2);
    assert_set_eq(&fl->blocks[0].instructions[3].live_after, after_mul, 1);
    assert_set_eq(&fl->blocks[0].instructions[5].live_before, before_return, 1);
    const MirRegisterLiveness *r0 = reg_of(fl, 0);
    assert(r0 && r0->has_definition && r0->first_definition == 0);
    assert(r0->has_use && r0->last_use == 3);
    assert(segment_has(r0, 0, 4));
    const MirRegisterLiveness *r1 = reg_of(fl, 1);
    assert(r1 && r1->first_definition == 1 && r1->last_use == 2);
    assert(segment_has(r1, 1, 3));
    const MirRegisterLiveness *r3 = reg_of(fl, 3);
    assert(r3 && r3->first_definition == 3 && r3->last_use == 5);
    assert(segment_has(r3, 3, 6));
    const MirRegisterLiveness *dead = reg_of(fl, 4);
    assert(dead && dead->has_definition && dead->first_definition == 4);
    assert(!dead->has_use && dead->segment_count == 0);
    mir_liveness_free(result);
    mir_module_free(module);
}
static void test_branch_merge(void){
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
    MirLiveness *result = analyze_ok(module);
    const MirFunctionLiveness *fl = &result->functions[0];
    assert(fl->block_count == 4);
    static const int both[] = {0, 1};
    static const int only1[] = {1};
    static const int def0[] = {0, 1};
    assert_set_eq(&fl->blocks[0].use, NULL, 0);
    assert_set_eq(&fl->blocks[0].def, def0, 2);
    assert_set_eq(&fl->blocks[0].live_out, both, 2);
    assert_set_eq(&fl->blocks[1].use, both, 2);
    assert_set_eq(&fl->blocks[1].def, only1, 1);
    assert_set_eq(&fl->blocks[1].live_in, both, 2);
    assert_set_eq(&fl->blocks[1].live_out, only1, 1);
    assert_set_eq(&fl->blocks[2].live_in, both, 2);
    assert_set_eq(&fl->blocks[2].live_out, only1, 1);
    assert_set_eq(&fl->blocks[3].use, only1, 1);
    assert_set_eq(&fl->blocks[3].live_in, only1, 1);
    assert_set_eq(&fl->blocks[3].live_out, NULL, 0);
    const MirRegisterLiveness *r1 = reg_of(fl, 1);
    assert(r1 && r1->segment_count == 4);
    assert(segment_has(r1, 1, 3));
    assert(segment_has(r1, 3, 5));
    assert(segment_has(r1, 5, 7));
    assert(segment_has(r1, 7, 8));
    mir_liveness_free(result);
    mir_module_free(module);
}
static void test_loop_back_edge(void){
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
    MirLiveness *result = analyze_ok(module);
    const MirFunctionLiveness *fl = &result->functions[0];
    static const int both[] = {0, 1};
    static const int only0[] = {0};
    static const int header_def[] = {2};
    static const int body_def[] = {0, 3};
    assert_set_eq(&fl->blocks[1].use, both, 2);
    assert_set_eq(&fl->blocks[1].def, header_def, 1);
    assert_set_eq(&fl->blocks[1].live_in, both, 2);
    assert_set_eq(&fl->blocks[1].live_out, both, 2);
    assert_set_eq(&fl->blocks[2].use, only0, 1);
    assert_set_eq(&fl->blocks[2].live_in, only0, 1);
    assert_set_eq(&fl->blocks[3].use, only0, 1);
    assert_set_eq(&fl->blocks[3].def, body_def, 2);
    assert_set_eq(&fl->blocks[3].live_in, both, 2);
    assert_set_eq(&fl->blocks[3].live_out, both, 2);
    const MirRegisterLiveness *r0 = reg_of(fl, 0);
    assert(r0 && r0->first_definition == 0 && r0->last_use == 7);
    assert(r0->segment_count >= 3);
    const MirRegisterLiveness *r1 = reg_of(fl, 1);
    assert(r1 && r1->segment_count >= 2);
    mir_liveness_free(result);
    mir_module_free(module);
}
static void test_unreachable_block(void){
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
    MirLiveness *result = analyze_ok(module);
    const MirFunctionLiveness *fl = &result->functions[0];
    static const int def1[] = {1};
    assert_set_eq(&fl->blocks[1].def, def1, 1);
    assert_set_eq(&fl->blocks[1].live_in, NULL, 0);
    assert_set_eq(&fl->blocks[1].live_out, NULL, 0);
    assert_set_eq(&fl->blocks[1].instructions[0].live_before, NULL, 0);
    assert_set_eq(&fl->blocks[1].instructions[0].live_after, NULL, 0);
    const MirRegisterLiveness *r1 = reg_of(fl, 1);
    assert(r1 && r1->has_definition && r1->first_definition == 2);
    assert(r1->segment_count == 0);
    mir_liveness_free(result);
    mir_module_free(module);
}
int main(void){
    test_straightline_and_dead_definition();
    test_branch_merge();
    test_loop_back_edge();
    test_unreachable_block();
    puts("mir liveness tests passed");
    return 0;
}
