#include <assert.h>
#include <math.h>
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
typedef struct {
    MirValueKind kind;
    int64_t integer;
    double floating;
} AValue;
typedef struct Frame {
    const MirAllocatedFunction *function;
    struct Frame *parent;
    AValue *phys;
    unsigned char *phys_defined;
    AValue *slots;
    unsigned char *slot_defined;
    AValue *spills;
    unsigned char *spill_defined;
    size_t spill_count;
} AFrame;
typedef struct {
    const MirAllocatedModule *module;
    const MirRegisterPool *pool;
    unsigned long long steps;
    AFrame *top;
} ACtx;
static AValue a_int(int64_t value){
    AValue out;
    out.kind = MIR_VALUE_INT;
    out.integer = value;
    out.floating = 0.0;
    return out;
}
static AValue a_float(double value){
    AValue out;
    out.kind = MIR_VALUE_FLOAT;
    out.integer = 0;
    out.floating = value;
    return out;
}
static int a_pool_index(const MirRegisterPool *pool, int physical){
    for (size_t i = 0; i < pool->register_count; i++){
        if (pool->registers[i].id == physical)
            return (int)i;
    }
    return -1;
}
static int a_phys_get(ACtx *ctx, AFrame *frame, int physical, AValue *out){
    int index = a_pool_index(ctx->pool, physical);
    if (index < 0 || !frame->phys_defined[index])
        return 0;
    *out = frame->phys[index];
    return 1;
}
static int a_phys_set(ACtx *ctx, AFrame *frame, int physical, AValue value){
    int index = a_pool_index(ctx->pool, physical);
    if (index < 0)
        return 0;
    frame->phys[index] = value;
    frame->phys_defined[index] = 1;
    return 1;
}
static int a_slot_index(const MirAllocatedFunction *function, int slot_id){
    for (size_t i = 0; i < function->slot_count; i++){
        if (function->slots[i].slot_id == slot_id)
            return (int)i;
    }
    return -1;
}
static int a_slot_index_by_variable(const MirAllocatedFunction *function, int variable_id){
    for (size_t i = 0; i < function->slot_count; i++){
        if (function->slots[i].variable_id == variable_id)
            return (int)i;
    }
    return -1;
}
static int a_resolve_slot(AFrame *frame, int slot_id, AFrame **owner_out, size_t *index_out){
    for (size_t i = 0; i < frame->function->capture_count; i++){
        const MirCapture *capture = &frame->function->captures[i];
        if (capture->slot_id != slot_id)
            continue;
        for (AFrame *ancestor = frame->parent; ancestor; ancestor = ancestor->parent){
            if (ancestor->function->id != capture->function_id)
                continue;
            int index = a_slot_index_by_variable(ancestor->function, capture->variable_id);
            if (index < 0)
                return 0;
            return a_resolve_slot(ancestor, ancestor->function->slots[index].slot_id, owner_out, index_out);
        }
        return 0;
    }
    int index = a_slot_index(frame->function, slot_id);
    if (index < 0)
        return 0;
    *owner_out = frame;
    *index_out = (size_t)index;
    return 1;
}
static int a_slot_load(AFrame *frame, int slot_id, AValue *out){
    AFrame *owner = NULL;
    size_t index = 0;
    if (!a_resolve_slot(frame, slot_id, &owner, &index) || !owner->slot_defined[index])
        return 0;
    *out = owner->slots[index];
    return 1;
}
static int a_slot_store(AFrame *frame, int slot_id, AValue value){
    AFrame *owner = NULL;
    size_t index = 0;
    if (!a_resolve_slot(frame, slot_id, &owner, &index))
        return 0;
    owner->slots[index] = value;
    owner->slot_defined[index] = 1;
    return 1;
}
static int a_operand_value(ACtx *ctx, AFrame *frame, const MirAllocatedOperand *operand, AValue *out){
    if (operand->kind == MIR_OPERAND_REGISTER)
        return a_phys_get(ctx, frame, operand->physical_register, out);
    if (operand->kind == MIR_OPERAND_SPILL){
        if (operand->spill_slot < 0 || (size_t)operand->spill_slot >= frame->spill_count || !frame->spill_defined[operand->spill_slot])
            return 0;
        *out = frame->spills[operand->spill_slot];
        return 1;
    }
    if (operand->kind == MIR_OPERAND_IMMEDIATE_INT){
        *out = a_int(operand->int_value);
        return 1;
    }
    *out = a_float(operand->float_value);
    return 1;
}
static int a_execute(ACtx *ctx, const MirAllocatedFunction *function, const AValue *arguments, size_t argument_count, unsigned depth, AValue *result);
static int a_call(ACtx *ctx, const MirAllocatedInstruction *instruction, AValue *arguments, size_t argument_count, unsigned depth, AValue *result){
    if (instruction->function_id < 0){
        double values[2] = {0.0, 0.0};
        for (size_t i = 0; i < argument_count && i < 2; i++){
            if (arguments[i].kind != MIR_VALUE_FLOAT)
                return 0;
            values[i] = arguments[i].floating;
        }
        double value = 0.0;
        if (strcmp(instruction->name, "pow") == 0 && argument_count == 2) value = pow(values[0], values[1]);
        else if (strcmp(instruction->name, "sin") == 0) value = sin(values[0]);
        else if (strcmp(instruction->name, "cos") == 0) value = cos(values[0]);
        else if (strcmp(instruction->name, "sqrt") == 0) value = sqrt(values[0]);
        else if (strcmp(instruction->name, "floor") == 0) value = floor(values[0]);
        else if (strcmp(instruction->name, "exp") == 0) value = exp(values[0]);
        else if (strcmp(instruction->name, "abs") == 0) value = fabs(values[0]);
        else return 0;
        *result = a_float(value);
        return 1;
    }
    if (depth >= 256)
        return 0;
    for (size_t f = 0; f < ctx->module->function_count; f++){
        if (ctx->module->functions[f].id == instruction->function_id)
            return a_execute(ctx, &ctx->module->functions[f], arguments, argument_count, depth + 1, result);
    }
    return 0;
}
static size_t a_spill_count(const MirAllocatedFunction *function){
    size_t count = 1;
    for (size_t p = 0; p < function->parameter_count; p++){
        if (function->parameters[p].location.kind == MIR_OPERAND_SPILL && function->parameters[p].location.spill_slot >= (int)count)
            count = (size_t)function->parameters[p].location.spill_slot + 1;
    }
    for (size_t b = 0; b < function->block_count; b++){
        for (size_t i = 0; i < function->blocks[b].instruction_count; i++){
            const MirAllocatedInstruction *instruction = &function->blocks[b].instructions[i];
            const MirAllocatedOperand *operands[3] = {&instruction->destination, &instruction->source1, &instruction->source2};
            for (size_t o = 0; o < 3; o++){
                if (operands[o]->kind == MIR_OPERAND_SPILL && operands[o]->spill_slot >= (int)count)
                    count = (size_t)operands[o]->spill_slot + 1;
            }
            for (size_t a = 0; a < instruction->argument_count; a++){
                if (instruction->arguments[a].kind == MIR_OPERAND_SPILL && instruction->arguments[a].spill_slot >= (int)count)
                    count = (size_t)instruction->arguments[a].spill_slot + 1;
            }
        }
    }
    return count;
}
static int a_execute(ACtx *ctx, const MirAllocatedFunction *function, const AValue *arguments, size_t argument_count, unsigned depth, AValue *result){
    AFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.function = function;
    size_t pool_count = ctx->pool->register_count;
    frame.phys = calloc(pool_count ? pool_count : 1, sizeof(*frame.phys));
    frame.phys_defined = calloc(pool_count ? pool_count : 1, sizeof(*frame.phys_defined));
    frame.slots = calloc(function->slot_count ? function->slot_count : 1, sizeof(*frame.slots));
    frame.slot_defined = calloc(function->slot_count ? function->slot_count : 1, sizeof(*frame.slot_defined));
    frame.spill_count = a_spill_count(function);
    frame.spills = calloc(frame.spill_count, sizeof(*frame.spills));
    frame.spill_defined = calloc(frame.spill_count, sizeof(*frame.spill_defined));
    if (!frame.phys || !frame.phys_defined || !frame.slots || !frame.slot_defined || !frame.spills || !frame.spill_defined)
        return 0;
    int ok = 1;
    for (size_t i = 0; i < argument_count && ok; i++){
        const MirAllocatedOperand *location = &function->parameters[i].location;
        if (location->kind == MIR_OPERAND_REGISTER)
            ok = a_phys_set(ctx, &frame, location->physical_register, arguments[i]);
        else if (location->spill_slot >= 0 && (size_t)location->spill_slot < frame.spill_count){
            frame.spills[location->spill_slot] = arguments[i];
            frame.spill_defined[location->spill_slot] = 1;
        } else ok = 0;
    }
    frame.parent = ctx->top;
    ctx->top = &frame;
    size_t block_id = 0;
    size_t pc = 0;
    int returned = 0;
    while (ok && !returned){
        if (block_id >= function->block_count || pc >= function->blocks[block_id].instruction_count){
            ok = 0;
            break;
        }
        if (++ctx->steps > 1000000){
            ok = 0;
            break;
        }
        const MirAllocatedInstruction *instruction = &function->blocks[block_id].instructions[pc];
        AValue left;
        AValue right;
        AValue value;
        switch (instruction->op){
        case MIR_ALLOC_CONST_INT:
            ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, a_int(instruction->int_value));
            pc++;
            break;
        case MIR_ALLOC_CONST_FLOAT:
            ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, a_float(instruction->float_value));
            pc++;
            break;
        case MIR_ALLOC_RELOAD:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value) &&
                 a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            pc++;
            break;
        case MIR_ALLOC_SPILL_STORE:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value) &&
                 instruction->destination.spill_slot >= 0 && (size_t)instruction->destination.spill_slot < frame.spill_count;
            if (ok){
                frame.spills[instruction->destination.spill_slot] = value;
                frame.spill_defined[instruction->destination.spill_slot] = 1;
            }
            pc++;
            break;
        case MIR_ALLOC_MOV:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value) &&
                 a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            pc++;
            break;
        case MIR_ALLOC_LOAD:
            ok = a_slot_load(&frame, instruction->slot_id, &value) &&
                 a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            pc++;
            break;
        case MIR_ALLOC_STORE:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value) && a_slot_store(&frame, instruction->slot_id, value);
            pc++;
            break;
        case MIR_ALLOC_NEG:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok){
                value = value.kind == MIR_VALUE_INT ? a_int(-value.integer) : a_float(-value.floating);
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            }
            pc++;
            break;
        case MIR_ALLOC_NOT:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok){
                int truthy = value.kind == MIR_VALUE_INT ? value.integer != 0 : value.floating != 0.0;
                value = value.kind == MIR_VALUE_INT ? a_int(truthy ? 0 : 1) : a_float(truthy ? 0.0 : 1.0);
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            }
            pc++;
            break;
        case MIR_ALLOC_ADD:
        case MIR_ALLOC_SUB:
        case MIR_ALLOC_MUL:
        case MIR_ALLOC_DIV:
        case MIR_ALLOC_POW:
        case MIR_ALLOC_AND:
        case MIR_ALLOC_OR:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &left) && a_operand_value(ctx, &frame, &instruction->source2, &right);
            if (ok){
                if (left.kind == MIR_VALUE_INT){
                    int64_t out = 0;
                    switch (instruction->op){
                    case MIR_ALLOC_ADD: out = left.integer + right.integer; break;
                    case MIR_ALLOC_SUB: out = left.integer - right.integer; break;
                    case MIR_ALLOC_MUL: out = left.integer * right.integer; break;
                    case MIR_ALLOC_DIV: out = right.integer ? left.integer / right.integer : 0; ok = right.integer != 0; break;
                    case MIR_ALLOC_AND: out = left.integer && right.integer; break;
                    default: out = left.integer || right.integer; break;
                    }
                    value = a_int(out);
                } else {
                    double out = 0.0;
                    switch (instruction->op){
                    case MIR_ALLOC_ADD: out = left.floating + right.floating; break;
                    case MIR_ALLOC_SUB: out = left.floating - right.floating; break;
                    case MIR_ALLOC_MUL: out = left.floating * right.floating; break;
                    case MIR_ALLOC_DIV: out = right.floating ? left.floating / right.floating : 0.0; ok = right.floating != 0.0; break;
                    case MIR_ALLOC_POW: out = pow(left.floating, right.floating); break;
                    case MIR_ALLOC_AND: out = left.floating != 0.0 && right.floating != 0.0; break;
                    default: out = left.floating != 0.0 || right.floating != 0.0; break;
                    }
                    value = a_float(out);
                }
            }
            if (ok)
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            pc++;
            break;
        case MIR_ALLOC_CMP: {
            int outcome = 0;
            ok = a_operand_value(ctx, &frame, &instruction->source1, &left) && a_operand_value(ctx, &frame, &instruction->source2, &right);
            if (ok && left.kind == MIR_VALUE_INT){
                switch (instruction->binary_op){
                case BINARY_EQ: outcome = left.integer == right.integer; break;
                case BINARY_NE: outcome = left.integer != right.integer; break;
                case BINARY_LT: outcome = left.integer < right.integer; break;
                case BINARY_LE: outcome = left.integer <= right.integer; break;
                case BINARY_GT: outcome = left.integer > right.integer; break;
                default: outcome = left.integer >= right.integer; break;
                }
            } else if (ok){
                switch (instruction->binary_op){
                case BINARY_EQ: outcome = left.floating == right.floating; break;
                case BINARY_NE: outcome = left.floating != right.floating; break;
                case BINARY_LT: outcome = left.floating < right.floating; break;
                case BINARY_LE: outcome = left.floating <= right.floating; break;
                case BINARY_GT: outcome = left.floating > right.floating; break;
                default: outcome = left.floating >= right.floating; break;
                }
            }
            if (ok)
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, a_int(outcome));
            pc++;
            break;
        }
        case MIR_ALLOC_FTOI:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok)
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, a_int((int64_t)value.floating));
            pc++;
            break;
        case MIR_ALLOC_ITOF:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok)
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, a_float((double)value.integer));
            pc++;
            break;
        case MIR_ALLOC_CALL: {
            AValue *args = instruction->argument_count ? malloc(instruction->argument_count * sizeof(*args)) : NULL;
            if (instruction->argument_count && !args)
                ok = 0;
            for (size_t a = 0; a < instruction->argument_count && ok; a++)
                ok = a_operand_value(ctx, &frame, &instruction->arguments[a], &args[a]);
            if (ok)
                ok = a_call(ctx, instruction, args, instruction->argument_count, depth, &value);
            free(args);
            if (ok)
                ok = a_phys_set(ctx, &frame, instruction->destination.physical_register, value);
            pc++;
            break;
        }
        case MIR_ALLOC_JUMP:
            block_id = (size_t)instruction->label_id;
            pc = 0;
            break;
        case MIR_ALLOC_BRANCH:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok){
                int truthy = value.kind == MIR_VALUE_INT ? value.integer != 0 : value.floating != 0.0;
                block_id = truthy ? (size_t)instruction->label_id : block_id + 1;
                pc = 0;
            }
            break;
        case MIR_ALLOC_RETURN:
            ok = a_operand_value(ctx, &frame, &instruction->source1, &value);
            if (ok){
                *result = value;
                returned = 1;
            }
            break;
        default:
            ok = 0;
            break;
        }
    }
    if (ctx->top == &frame)
        ctx->top = frame.parent;
    free(frame.phys);
    free(frame.phys_defined);
    free(frame.slots);
    free(frame.slot_defined);
    free(frame.spills);
    free(frame.spill_defined);
    return ok;
}
static double allocated_eval(const MirAllocatedModule *module, const MirRegisterPool *pool){
    ACtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.module = module;
    ctx.pool = pool;
    const MirAllocatedFunction *main_fn = NULL;
    for (size_t i = 0; i < module->function_count; i++){
        if (strcmp(module->functions[i].name, "main") == 0)
            main_fn = &module->functions[i];
    }
    assert(main_fn != NULL);
    AValue result;
    assert(a_execute(&ctx, main_fn, NULL, 0, 0, &result));
    return result.kind == MIR_VALUE_INT ? (double)result.integer : result.floating;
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
static void check_allocated(const char *source, double expected, MirPhysicalRegister *pool_regs, size_t pool_count){
    MirModule *mir = lower_mir(source);
    double mir_result = 0.0;
    assert(mir_interpret(mir, &mir_result) == MIR_INTERPRETER_OK);
    assert(mir_result == expected);
    MirRegisterPool pool = {pool_regs, pool_count};
    MirAllocation *allocation = allocate_ok(mir, &pool);
    MirAllocatedModule *allocated = rewrite_ok(mir, &pool, allocation);
    double allocated_result = allocated_eval(allocated, &pool);
    assert(allocated_result == expected);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(mir);
}
static void test_lowered_equivalence(void){
    MirPhysicalRegister float2[] = {{20, MIR_VALUE_FLOAT}, {21, MIR_VALUE_FLOAT}, {22, MIR_VALUE_INT}};
    check_allocated("{ let x = 10; let y = 20; x + y * 2 }", 50, float2, 3);
    check_allocated("{ let x = 1; { let x = 2 }; x }", 1, float2, 3);
    check_allocated("{ let x = 5; if (x > 3) { x = 1 } else { x = 2 } x }", 1, float2, 3);
    check_allocated("{ let i = 0; let acc = 0; while (i < 5) { acc = acc + i; i = i + 1 } acc }", 10, float2, 3);
    check_allocated("{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(6) }", 720, float2, 3);
    check_allocated("{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() + inc() }", 6, float2, 3);
    check_allocated("{ pow(2, 10) + sqrt(49) }", 1031, float2, 3);
    MirPhysicalRegister mixed[] = {{20, MIR_VALUE_FLOAT}, {21, MIR_VALUE_FLOAT}, {22, MIR_VALUE_INT}};
    check_allocated("{ let c = (1 < 2) + 5; c }", 6, mixed, 3);
}
static int allocated_equal(const MirAllocatedModule *a, const MirAllocatedModule *b){
    if (a->function_count != b->function_count)
        return 0;
    for (size_t f = 0; f < a->function_count; f++){
        if (a->functions[f].block_count != b->functions[f].block_count)
            return 0;
        for (size_t bl = 0; bl < a->functions[f].block_count; bl++){
            const MirAllocatedBlock *ba = &a->functions[f].blocks[bl];
            const MirAllocatedBlock *bb = &b->functions[f].blocks[bl];
            if (ba->instruction_count != bb->instruction_count || ba->successor_count != bb->successor_count)
                return 0;
            for (size_t i = 0; i < ba->instruction_count; i++){
                const MirAllocatedInstruction *ia = &ba->instructions[i];
                const MirAllocatedInstruction *ib = &bb->instructions[i];
                if (ia->op != ib->op || ia->destination.physical_register != ib->destination.physical_register ||
                    ia->destination.spill_slot != ib->destination.spill_slot ||
                    ia->source1.physical_register != ib->source1.physical_register ||
                    ia->source1.spill_slot != ib->source1.spill_slot ||
                    ia->source2.physical_register != ib->source2.physical_register ||
                    ia->argument_count != ib->argument_count)
                    return 0;
            }
        }
    }
    return 1;
}
static void test_determinism_locations_and_invalid(void){
    MirModule *mir = lower_mir("{\nlet x = 40\nx + 2 }");
    MirPhysicalRegister pool_regs[] = {{20, MIR_VALUE_FLOAT}, {21, MIR_VALUE_FLOAT}};
    MirRegisterPool pool = {pool_regs, 2};
    MirAllocation *allocation = allocate_ok(mir, &pool);
    MirAllocatedModule *first = rewrite_ok(mir, &pool, allocation);
    MirAllocatedModule *second = rewrite_ok(mir, &pool, allocation);
    assert(allocated_equal(first, second));
    int saw_line2 = 0;
    for (size_t b = 0; b < first->functions[0].block_count; b++){
        for (size_t i = 0; i < first->functions[0].blocks[b].instruction_count; i++){
            if (first->functions[0].blocks[b].instructions[i].line == 2)
                saw_line2 = 1;
        }
    }
    assert(saw_line2);
    assert(allocated_eval(first, &pool) == 42.0);
    MirAllocatedModule *out = (MirAllocatedModule *)1;
    assert(mir_rewrite_allocate(NULL, &pool, allocation, &out) == MIR_REWRITE_INVALID_MODULE);
    assert(out == NULL);
    assert(mir_rewrite_allocate(mir, NULL, allocation, &out) == MIR_REWRITE_INVALID_POOL);
    assert(mir_allocated_validate(mir, &pool, allocation, NULL) == MIR_REWRITE_INVALID_ALLOCATION);
    assert(strcmp(mir_rewrite_status_string(MIR_REWRITE_NO_TEMP_REGISTER), "no temporary register") == 0);
    assert(mir_rewrite_status_string((MirRewriteStatus)999) != NULL);
    mir_allocated_free(first);
    mir_allocated_free(second);
    mir_allocation_free(allocation);
    mir_module_free(mir);
}
static void test_allocated_validator_rejects(void){
    MirModule *module = make_straightline();
    MirPhysicalRegister pool_regs[] = {{5, MIR_VALUE_INT}, {6, MIR_VALUE_INT}};
    MirRegisterPool pool = {pool_regs, 2};
    MirAllocation *allocation = allocate_ok(module, &pool);
    MirAllocatedModule *allocated = rewrite_ok(module, &pool, allocation);
    MirAllocatedInstruction *add = NULL;
    MirAllocatedInstruction *mul = NULL;
    MirAllocatedInstruction *reload = NULL;
    MirAllocatedInstruction *spill_store = NULL;
    MirAllocatedBlock *block = &allocated->functions[0].blocks[0];
    for (size_t i = 0; i < block->instruction_count; i++){
        switch (block->instructions[i].op){
        case MIR_ALLOC_ADD: add = &block->instructions[i]; break;
        case MIR_ALLOC_MUL: mul = &block->instructions[i]; break;
        case MIR_ALLOC_RELOAD: reload = &block->instructions[i]; break;
        case MIR_ALLOC_SPILL_STORE: spill_store = &block->instructions[i]; break;
        default: break;
        }
    }
    assert(add && mul && reload && spill_store);
    add->source1.physical_register = 999;
    assert(mir_allocated_validate(module, &pool, allocation, allocated) == MIR_REWRITE_INVALID_ALLOCATION);
    add->source1.physical_register = assignment_of(&allocation->functions[0], 0)->physical_register;
    spill_store->destination.spill_slot = 7;
    assert(mir_allocated_validate(module, &pool, allocation, allocated) == MIR_REWRITE_INVALID_ALLOCATION);
    spill_store->destination.spill_slot = 0;
    mul->source1.value_kind = MIR_VALUE_FLOAT;
    assert(mir_allocated_validate(module, &pool, allocation, allocated) == MIR_REWRITE_INVALID_ALLOCATION);
    mul->source1.value_kind = MIR_VALUE_INT;
    MirAllocatedInstruction tmp = *reload;
    size_t reload_index = (size_t)(reload - block->instructions);
    size_t mul_index = (size_t)(mul - block->instructions);
    block->instructions[reload_index] = block->instructions[mul_index];
    block->instructions[mul_index] = tmp;
    assert(mir_allocated_validate(module, &pool, allocation, allocated) == MIR_REWRITE_INVALID_ALLOCATION);
    mir_allocated_free(allocated);
    mir_allocation_free(allocation);
    mir_module_free(module);
    module = make_straightline();
    allocation = allocate_ok(module, &pool);
    allocation->functions[0].assignments[0].physical_register = 999;
    MirAllocatedModule *out = (MirAllocatedModule *)1;
    assert(mir_rewrite_allocate(module, &pool, allocation, &out) == MIR_REWRITE_INVALID_ALLOCATION);
    assert(out == NULL);
    mir_allocation_free(allocation);
    mir_module_free(module);
}
int main(void){
    test_no_spill_rewrite();
    test_one_spilled_operand();
    test_multiple_spilled_operands();
    test_repeated_use_same_spilled_register();
    test_no_temp_register();
    test_lowered_equivalence();
    test_determinism_locations_and_invalid();
    test_allocated_validator_rejects();
    puts("mir rewrite tests passed");
    return 0;
}
