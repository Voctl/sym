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
#include "mir_alloc.h"
#include "mir_rewrite.h"
#include "mir_interpreter.h"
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
static MirAllocation *allocate_ok(const MirModule *module, const MirRegisterPool *pool){
    MirAllocation *allocation = NULL;
    assert(mir_allocate(module, pool, &allocation) == MIR_ALLOC_OK);
    assert(allocation != NULL);
    assert(mir_allocation_validate(module, pool, allocation) == MIR_ALLOC_OK);
    return allocation;
}
static const MirVRegAssignment *assignment_of(const MirFunctionAllocation *function, int vreg){
    for (size_t i = 0; i < function->assignment_count; i++){
        if (function->assignments[i].vreg == vreg)
            return &function->assignments[i];
    }
    return NULL;
}
static void assert_register(const MirVRegAssignment *assignment, int physical){
    assert(assignment != NULL);
    assert(assignment->location == MIR_LOCATION_REGISTER);
    assert(assignment->physical_register == physical);
    assert(assignment->spill_slot == -1);
}
static void assert_spill(const MirVRegAssignment *assignment, int slot){
    assert(assignment != NULL);
    assert(assignment->location == MIR_LOCATION_SPILL);
    assert(assignment->physical_register == -1);
    assert(assignment->spill_slot == slot);
}
static MirModule *make_straightline(void){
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
    return module;
}
static MirAllocatedModule *rewrite_ok(const MirModule *module, const MirRegisterPool *pool, const MirAllocation *allocation){
    MirAllocatedModule *allocated = NULL;
    assert(mir_rewrite_allocate(module, pool, allocation, &allocated) == MIR_REWRITE_OK);
    assert(allocated != NULL);
    assert(allocated != NULL);
    assert(mir_allocated_validate(module, pool, allocation, allocated) == MIR_REWRITE_OK);
    return allocated;
}
static size_t count_alloc_op(const MirAllocatedModule *module, MirAllocOp op){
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
static const MirAllocatedInstruction *find_alloc_op(const MirAllocatedModule *module, MirAllocOp op){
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
static void print_module_to_buffer(const MirModule *module, char *buffer, size_t capacity){
    FILE *file = tmpfile();
    assert(file != NULL);
    mir_print(file, module);
    rewind(file);
    size_t length = fread(buffer, 1, capacity - 1, file);
    buffer[length] = '\0';
    fclose(file);
    assert(length > 0);
}
static void test_no_spill_rewrite(void){
    MirModule *module = make_straightline();
    char before[8192];
    print_module_to_buffer(module, before, sizeof(before));
    MirPhysicalRegister pool_regs[] = {{10, MIR_VALUE_INT}, {11, MIR_VALUE_INT}, {12, MIR_VALUE_INT}, {13, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 4};
    MirAllocation *allocation = allocate_ok(module, &pool);
    MirAllocatedModule *allocated = rewrite_ok(module, &pool, allocation);
    assert(count_alloc_op(allocated, MIR_ALLOC_RELOAD) == 0);
    assert(count_alloc_op(allocated, MIR_ALLOC_SPILL_STORE) == 0);
    assert(count_alloc_op(allocated, MIR_ALLOC_ADD) == 1);
    const MirAllocatedInstruction *add = find_alloc_op(allocated, MIR_ALLOC_ADD);
    assert(add != NULL);
    assert(add->destination.kind == MIR_OPERAND_REGISTER);
    assert(add->destination.physical_register == assignment_of(&allocation->functions[0], 2)->physical_register);
    assert(add->source1.physical_register == assignment_of(&allocation->functions[0], 0)->physical_register);
    assert(add->source2.physical_register == assignment_of(&allocation->functions[0], 1)->physical_register);
    assert(add->destination.virtual_register == 2);
    char after[8192];
    print_module_to_buffer(module, after, sizeof(after));
    assert(strcmp(before, after) == 0);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
static void test_one_spilled_operand(void){
    MirModule *module = make_straightline();
    MirPhysicalRegister pool_regs[] = {{5, MIR_VALUE_INT}, {6, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 2};
    MirAllocation *allocation = allocate_ok(module, &pool);
    assert_spill(assignment_of(&allocation->functions[0], 2), 0);
    MirAllocatedModule *allocated = rewrite_ok(module, &pool, allocation);
    assert(count_alloc_op(allocated, MIR_ALLOC_RELOAD) == 1);
    assert(count_alloc_op(allocated, MIR_ALLOC_SPILL_STORE) == 1);
    const MirAllocatedBlock *block = &allocated->functions[0].blocks[0];
    size_t add_index = SIZE_MAX;
    for (size_t i = 0; i < block->instruction_count; i++){
        if (block->instructions[i].op == MIR_ALLOC_ADD){
            add_index = i;
            break;
        }
    }
    assert(add_index != SIZE_MAX);
    assert(block->instructions[add_index + 1].op == MIR_ALLOC_SPILL_STORE);
    assert(block->instructions[add_index + 1].destination.spill_slot == 0);
    assert(block->instructions[add_index].destination.physical_register == block->instructions[add_index + 1].source1.physical_register);
    size_t mul_index = SIZE_MAX;
    for (size_t i = 0; i < block->instruction_count; i++){
        if (block->instructions[i].op == MIR_ALLOC_MUL){
            mul_index = i;
            break;
        }
    }
    assert(mul_index != SIZE_MAX);
    assert(block->instructions[mul_index - 1].op == MIR_ALLOC_RELOAD);
    assert(block->instructions[mul_index - 1].source1.spill_slot == 0);
    assert(block->instructions[mul_index].source1.physical_register == block->instructions[mul_index - 1].destination.physical_register);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
static MirAllocation *manual_allocation(const MirVRegAssignment *assignments, size_t count){
    MirAllocation *allocation = calloc(1, sizeof(*allocation));
    assert(allocation != NULL);
    allocation->functions = calloc(1, sizeof(*allocation->functions));
    assert(allocation->functions != NULL);
    allocation->function_count = 1;
    allocation->functions[0].function_id = 0;
    allocation->functions[0].assignments = malloc(count * sizeof(*assignments));
    assert(allocation->functions[0].assignments != NULL);
    memcpy(allocation->functions[0].assignments, assignments, count * sizeof(*assignments));
    allocation->functions[0].assignment_count = count;
    return allocation;
}
static MirModule *make_chain(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *block = hand_block(function, 6);
    hand_instr(block, 0, MIR_CONST_INT, 0, -1, -1);
    block->instructions[0].int_value = 3;
    hand_instr(block, 1, MIR_CONST_INT, 1, -1, -1);
    block->instructions[1].int_value = 4;
    hand_instr(block, 2, MIR_ADD, 2, 0, 1);
    block->instructions[2].kind = MIR_VALUE_INT;
    hand_instr(block, 3, MIR_ADD, 3, 2, 0);
    block->instructions[3].kind = MIR_VALUE_INT;
    hand_instr(block, 4, MIR_ADD, 4, 3, 1);
    block->instructions[4].kind = MIR_VALUE_INT;
    hand_instr(block, 5, MIR_RETURN, -1, 4, -1);
    hand_finalize(function);
    return module;
}
static const MirAllocatedOperand *find_alloc_dest(MirAllocatedModule *module, int vreg, size_t *block_index, size_t *instr_index){
    for (size_t f = 0; f < module->function_count; f++){
        for (size_t b = 0; b < module->functions[f].block_count; b++){
            for (size_t i = 0; i < module->functions[f].blocks[b].instruction_count; i++){
                const MirAllocatedInstruction *instruction = &module->functions[f].blocks[b].instructions[i];
                if (instruction->destination.virtual_register == vreg && instruction->op != MIR_ALLOC_RELOAD && instruction->op != MIR_ALLOC_SPILL_STORE){
                    *block_index = b;
                    *instr_index = i;
                    return &instruction->destination;
                }
            }
        }
    }
    return NULL;
}
static void test_multiple_spilled_operands(void){
    MirModule *module = make_chain();
    MirVRegAssignment assignments[] = {
        {0, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 0},
        {1, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 1},
        {2, MIR_VALUE_INT, MIR_LOCATION_REGISTER, 10, -1},
        {3, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 2},
        {4, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 0}
    };
    MirAllocation *allocation = manual_allocation(assignments, 5);
    MirPhysicalRegister pool_regs[] = {{10, MIR_VALUE_INT}, {11, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 2};
    assert(mir_allocation_validate(module, &pool, allocation) == MIR_ALLOC_OK);
    MirAllocatedModule *allocated = rewrite_ok(module, &pool, allocation);
    size_t block_index = 0;
    size_t instr_index = 0;
    const MirAllocatedOperand *dest4 = find_alloc_dest(allocated, 4, &block_index, &instr_index);
    assert(dest4 != NULL);
    const MirAllocatedBlock *block = &allocated->functions[0].blocks[block_index];
    const MirAllocatedInstruction *add4 = &block->instructions[instr_index];
    assert(block->instructions[instr_index - 1].op == MIR_ALLOC_RELOAD);
    assert(block->instructions[instr_index - 2].op == MIR_ALLOC_RELOAD);
    assert(block->instructions[instr_index - 2].source1.spill_slot == 2);
    assert(block->instructions[instr_index - 1].source1.spill_slot == 1);
    assert(add4->source1.physical_register != add4->source2.physical_register);
    assert(add4->destination.physical_register == add4->source1.physical_register);
    assert(block->instructions[instr_index + 1].op == MIR_ALLOC_SPILL_STORE);
    assert(block->instructions[instr_index + 1].destination.spill_slot == 0);
    size_t slot0_stores = 0;
    for (size_t i = 0; i < block->instruction_count; i++){
        if (block->instructions[i].op == MIR_ALLOC_SPILL_STORE && block->instructions[i].destination.spill_slot == 0)
            slot0_stores++;
    }
    assert(slot0_stores == 2);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
static void test_repeated_use_same_spilled_register(void){
    MirModule *module = hand_module(1);
    MirFunction *function = hand_function(module, 0, "main", MIR_VALUE_INT);
    MirBasicBlock *block = hand_block(function, 3);
    hand_instr(block, 0, MIR_CONST_INT, 0, -1, -1);
    block->instructions[0].int_value = 21;
    hand_instr(block, 1, MIR_ADD, 1, 0, 0);
    block->instructions[1].kind = MIR_VALUE_INT;
    hand_instr(block, 2, MIR_RETURN, -1, 1, -1);
    hand_finalize(function);
    MirVRegAssignment assignments[] = {
        {0, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 0},
        {1, MIR_VALUE_INT, MIR_LOCATION_REGISTER, 10, -1}
    };
    MirAllocation *allocation = manual_allocation(assignments, 2);
    MirPhysicalRegister pool_regs[] = {{10, MIR_VALUE_INT}, {11, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 2};
    assert(mir_allocation_validate(module, &pool, allocation) == MIR_ALLOC_OK);
    MirAllocatedModule *allocated = rewrite_ok(module, &pool, allocation);
    assert(count_alloc_op(allocated, MIR_ALLOC_RELOAD) == 1);
    const MirAllocatedInstruction *add = find_alloc_op(allocated, MIR_ALLOC_ADD);
    assert(add != NULL);
    assert(add->source1.physical_register == add->source2.physical_register);
    assert(add->source1.physical_register == 10);
    assert(add->destination.physical_register == 10);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
static void test_no_temp_register(void){
    MirModule *module = make_chain();
    MirVRegAssignment assignments[] = {
        {0, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 0},
        {1, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 1},
        {2, MIR_VALUE_INT, MIR_LOCATION_REGISTER, 10, -1},
        {3, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 2},
        {4, MIR_VALUE_INT, MIR_LOCATION_SPILL, -1, 0}
    };
    MirAllocation *allocation = manual_allocation(assignments, 5);
    MirPhysicalRegister pool_regs[] = {{10, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 1};
    assert(mir_allocation_validate(module, &pool, allocation) == MIR_ALLOC_OK);
    MirAllocatedModule *allocated = (MirAllocatedModule *)1;
    assert(mir_rewrite_allocate(module, &pool, allocation, &allocated) == MIR_REWRITE_NO_TEMP_REGISTER);
    assert(allocated == NULL);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
int main(void){
    test_no_spill_rewrite();
    test_one_spilled_operand();
    test_multiple_spilled_operands();
    test_repeated_use_same_spilled_register();
    test_no_temp_register();
    puts("mir rewrite tests passed");
    return 0;
}
