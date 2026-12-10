#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x86_target.h"
#include "x86_mir.h"
static void test_register_descriptions(void){
    assert(X86_REGISTER_COUNT == 32);
    for (int r = 0; r < X86_REGISTER_COUNT; r++){
        const X86RegisterInfo *info = x86_register_info((X86Reg)r);
        assert(info != NULL && info->name != NULL && info->name[0]);
        assert(info->id == (X86Reg)r);
        for (int o = 0; o < r; o++){
            const X86RegisterInfo *other = x86_register_info((X86Reg)o);
            if (other->reg_class == info->reg_class)
                assert(other->encoding != info->encoding);
        }
    }
    assert(x86_register_info((X86Reg)999) == NULL);
    assert(x86_register_is_valid(X86_R15));
    assert(!x86_register_is_valid((X86Reg)32));
    const X86RegisterInfo *rbp = x86_register_info(X86_RBP);
    assert(rbp->reserved && rbp->callee_saved && !rbp->caller_saved);
    const X86RegisterInfo *rsp = x86_register_info(X86_RSP);
    assert(rsp->reserved && !rsp->caller_saved && !rsp->callee_saved);
    assert(x86_register_info(X86_RBX)->callee_saved);
    assert(x86_register_info(X86_R12)->callee_saved);
    assert(x86_register_info(X86_RAX)->caller_saved);
    assert(x86_register_info(X86_R10)->caller_saved);
    assert(x86_register_info(X86_XMM0)->caller_saved);
    assert(x86_register_info(X86_XMM15)->caller_saved);
    assert(x86_register_info(X86_RDI)->argument_index == 0);
    assert(x86_register_info(X86_RSI)->argument_index == 1);
    assert(x86_register_info(X86_RDX)->argument_index == 2);
    assert(x86_register_info(X86_RCX)->argument_index == 3);
    assert(x86_register_info(X86_R8)->argument_index == 4);
    assert(x86_register_info(X86_R9)->argument_index == 5);
    for (int i = 0; i < 8; i++)
        assert(x86_register_info((X86Reg)(X86_XMM0 + i))->argument_index == i);
    assert(strcmp(x86_register_name(X86_RAX, 64), "rax") == 0);
    assert(strcmp(x86_register_name(X86_RAX, 32), "eax") == 0);
    assert(strcmp(x86_register_name(X86_R8, 32), "r8d") == 0);
    assert(strcmp(x86_register_name(X86_RSP, 8), "spl") == 0);
    assert(strcmp(x86_register_name(X86_R9, 8), "r9b") == 0);
    assert(strcmp(x86_register_name(X86_XMM3, 128), "xmm3") == 0);
    assert(x86_class_for_kind(MIR_VALUE_INT) == X86_CLASS_GP);
    assert(x86_class_for_kind(MIR_VALUE_FLOAT) == X86_CLASS_XMM);
    assert(x86_class_for_kind((MirValueKind)999) == -1);
}
static void test_resolve_pool(void){
    MirPhysicalRegister abstract[] = {{20, MIR_VALUE_INT}, {21, MIR_VALUE_FLOAT}, {22, MIR_VALUE_INT}};
    MirRegisterPool pool = {abstract, 3};
    X86RegisterMapping mappings[] = {
        {20, X86_RCX, 64},
        {21, X86_XMM1, 128},
        {22, X86_R8, 64}
    };
    X86RegisterMap map = {mappings, 3};
    MirPhysicalRegister resolved[3];
    MirRegisterPool resolved_pool;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_OK);
    assert(resolved_pool.register_count == 3);
    assert(resolved[0].id == X86_RCX && resolved[0].kind == MIR_VALUE_INT);
    assert(resolved[1].id == X86_XMM1 && resolved[1].kind == MIR_VALUE_FLOAT);
    assert(resolved[2].id == X86_R8);
    X86Reg physical;
    assert(x86_physical_for_abstract(&map, 22, &physical) == X86_TARGET_OK && physical == X86_R8);
    assert(x86_physical_for_abstract(&map, 99, &physical) == X86_TARGET_MISSING_MAPPING);
}
static void test_resolve_rejections(void){
    MirPhysicalRegister abstract[] = {{20, MIR_VALUE_INT}, {21, MIR_VALUE_FLOAT}};
    MirRegisterPool pool = {abstract, 2};
    MirPhysicalRegister resolved[2];
    MirRegisterPool resolved_pool;
    MirPhysicalRegister dup_abstract_pool[] = {{20, MIR_VALUE_INT}, {22, MIR_VALUE_INT}};
    MirRegisterPool dup_pool = {dup_abstract_pool, 2};
    X86RegisterMapping dup_physical[] = {{20, X86_RCX, 64}, {22, X86_RCX, 64}};
    X86RegisterMap map = {dup_physical, 2};
    assert(x86_resolve_pool(&dup_pool, &map, resolved, &resolved_pool) == X86_TARGET_DUPLICATE_MAPPING);
    X86RegisterMapping dup_abstract[] = {{20, X86_RCX, 64}, {20, X86_RDX, 64}, {21, X86_XMM1, 128}};
    map.mappings = dup_abstract;
    map.mapping_count = 3;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_DUPLICATE_MAPPING);
    X86RegisterMapping missing[] = {{20, X86_RCX, 64}};
    map.mappings = missing;
    map.mapping_count = 1;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_MISSING_MAPPING);
    X86RegisterMapping unknown[] = {{20, X86_RCX, 64}, {21, X86_XMM1, 128}, {99, X86_R10, 64}};
    map.mappings = unknown;
    map.mapping_count = 3;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_INVALID_MAP);
    X86RegisterMapping reserved[] = {{20, X86_RBP, 64}, {21, X86_XMM1, 128}};
    map.mappings = reserved;
    map.mapping_count = 2;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_RESERVED_REGISTER);
    X86RegisterMapping reserved_rsp[] = {{20, X86_RSP, 64}, {21, X86_XMM1, 128}};
    map.mappings = reserved_rsp;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_RESERVED_REGISTER);
    X86RegisterMapping wrong_class[] = {{20, X86_XMM2, 128}, {21, X86_XMM1, 128}};
    map.mappings = wrong_class;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_CLASS_MISMATCH);
    X86RegisterMapping wrong_width[] = {{20, X86_RCX, 32}, {21, X86_XMM1, 128}};
    map.mappings = wrong_width;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_CLASS_MISMATCH);
    X86RegisterMapping invalid_reg[] = {{20, (X86Reg)999, 64}, {21, X86_XMM1, 128}};
    map.mappings = invalid_reg;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_INVALID_REGISTER);
    assert(x86_resolve_pool(NULL, &map, resolved, &resolved_pool) == X86_TARGET_INVALID_MAP);
    assert(strcmp(x86_target_status_string(X86_TARGET_RESERVED_REGISTER), "reserved register") == 0);
    assert(x86_target_status_string((X86TargetStatus)999) != NULL);
}
static void test_default_mapping(void){
    MirPhysicalRegister abstract[] = {{100, MIR_VALUE_INT}, {101, MIR_VALUE_INT}, {200, MIR_VALUE_FLOAT}};
    MirRegisterPool pool = {abstract, 3};
    X86RegisterMapping mappings[3];
    X86RegisterMap map;
    assert(x86_default_mapping(&pool, mappings, &map) == X86_TARGET_OK);
    assert(map.mapping_count == 3);
    assert(mappings[0].physical == X86_RCX && mappings[0].width_bits == 64);
    assert(mappings[1].physical == X86_RSI);
    assert(mappings[2].physical == X86_XMM1 && mappings[2].width_bits == 128);
    MirPhysicalRegister resolved[3];
    MirRegisterPool resolved_pool;
    assert(x86_resolve_pool(&pool, &map, resolved, &resolved_pool) == X86_TARGET_OK);
    assert(resolved[0].id == X86_RCX && resolved[2].id == X86_XMM1);
    MirPhysicalRegister many[13];
    for (int i = 0; i < 13; i++){
        many[i].id = 300 + i;
        many[i].kind = MIR_VALUE_INT;
    }
    MirRegisterPool many_pool = {many, 13};
    X86RegisterMapping many_mappings[13];
    X86RegisterMap many_map;
    assert(x86_default_mapping(&many_pool, many_mappings, &many_map) == X86_TARGET_INVALID_MAP);
}
int main(void){
    test_register_descriptions();
    test_resolve_pool();
    test_resolve_rejections();
    test_default_mapping();
    puts("x86 target tests passed");
    return 0;
}
