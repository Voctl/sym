/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdio.h>
#include <string.h>
#include "sym_types.h"
const char *sym_type_name(SymType type){
    switch (type){
    case SYM_TYPE_VOID: return "void";
    case SYM_TYPE_BOOL: return "bool";
    case SYM_TYPE_I8: return "i8";
    case SYM_TYPE_I16: return "i16";
    case SYM_TYPE_I32: return "i32";
    case SYM_TYPE_I64: return "i64";
    case SYM_TYPE_U8: return "u8";
    case SYM_TYPE_U16: return "u16";
    case SYM_TYPE_U32: return "u32";
    case SYM_TYPE_U64: return "u64";
    case SYM_TYPE_F32: return "f32";
    case SYM_TYPE_F64: return "f64";
    case SYM_TYPE_CHAR: return "char";
    default: return "<none>";
    }
}
SymType sym_type_from_name(const char *name, size_t length){
    static const struct { const char *name; SymType type; } types[] = {
        {"void", SYM_TYPE_VOID}, {"bool", SYM_TYPE_BOOL},
        {"i8", SYM_TYPE_I8}, {"i16", SYM_TYPE_I16},
        {"i32", SYM_TYPE_I32}, {"i64", SYM_TYPE_I64},
        {"u8", SYM_TYPE_U8}, {"u16", SYM_TYPE_U16},
        {"u32", SYM_TYPE_U32}, {"u64", SYM_TYPE_U64},
        {"f32", SYM_TYPE_F32}, {"f64", SYM_TYPE_F64},
        {"char", SYM_TYPE_CHAR}
    };
    if (!name)
        return SYM_TYPE_INVALID;
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); i++){
        if (strlen(types[i].name) == length && memcmp(name, types[i].name, length) == 0)
            return types[i].type;
    }
    return SYM_TYPE_INVALID;
}
int sym_type_is_integer(SymType type){
    switch (type){
    case SYM_TYPE_I8:
    case SYM_TYPE_I16:
    case SYM_TYPE_I32:
    case SYM_TYPE_I64:
    case SYM_TYPE_U8:
    case SYM_TYPE_U16:
    case SYM_TYPE_U32:
    case SYM_TYPE_U64:
    case SYM_TYPE_CHAR:
        return 1;
    default:
        return 0;
    }
}
int sym_type_is_signed(SymType type){
    switch (type){
    case SYM_TYPE_I8:
    case SYM_TYPE_I16:
    case SYM_TYPE_I32:
    case SYM_TYPE_I64:
        return 1;
    default:
        return 0;
    }
}
int sym_type_is_float(SymType type){
    return type == SYM_TYPE_F32 || type == SYM_TYPE_F64;
}
size_t sym_type_size(SymType type){
    switch (type){
    case SYM_TYPE_VOID: return 0;
    case SYM_TYPE_BOOL: return 1;
    case SYM_TYPE_I8:
    case SYM_TYPE_U8:
    case SYM_TYPE_CHAR: return 1;
    case SYM_TYPE_I16:
    case SYM_TYPE_U16: return 2;
    case SYM_TYPE_I32:
    case SYM_TYPE_U32:
    case SYM_TYPE_F32: return 4;
    case SYM_TYPE_I64:
    case SYM_TYPE_U64:
    case SYM_TYPE_F64: return 8;
    default: return 0;
    }
}
size_t sym_type_alignment(SymType type){
    size_t size = sym_type_size(type);
    return size ? size : 1;
}
int sym_type_lowering_supported(SymType type){
    return type == SYM_TYPE_I8 || type == SYM_TYPE_I16 || type == SYM_TYPE_I32 ||
           type == SYM_TYPE_I64 || type == SYM_TYPE_U8 || type == SYM_TYPE_U16 ||
           type == SYM_TYPE_U32 || type == SYM_TYPE_U64 ||
           type == SYM_TYPE_F64 || type == SYM_TYPE_BOOL;
}
const char *sym_type_status_note(SymType type){
    (void)type;
    return "integer, f64, bool, pointer and array types are lowered; f32 is not supported yet";
}
SymTypeRef sym_type_ref_scalar(SymType type){
    SymTypeRef ref;
    ref.kind = SYM_TYPE_REF_SCALAR;
    ref.scalar = type;
    ref.pointee_const = 0;
    ref.array_length = 0;
    return ref;
}
SymTypeRef sym_type_ref_pointer(SymType pointee, int pointee_const){
    SymTypeRef ref;
    ref.kind = SYM_TYPE_REF_POINTER;
    ref.scalar = pointee;
    ref.pointee_const = pointee_const ? 1 : 0;
    ref.array_length = 0;
    return ref;
}
SymTypeRef sym_type_ref_array(SymType element, size_t length){
    SymTypeRef ref;
    ref.kind = SYM_TYPE_REF_ARRAY;
    ref.scalar = element;
    ref.pointee_const = 0;
    ref.array_length = length;
    return ref;
}
int sym_type_ref_is_invalid(SymTypeRef type){
    return type.kind == SYM_TYPE_REF_SCALAR && type.scalar == SYM_TYPE_INVALID;
}
int sym_type_ref_equal(SymTypeRef a, SymTypeRef b){
    if (a.kind != b.kind)
        return 0;
    switch (a.kind){
    case SYM_TYPE_REF_SCALAR:
    case SYM_TYPE_REF_NULL:
        return a.scalar == b.scalar;
    case SYM_TYPE_REF_POINTER:
        return a.scalar == b.scalar && a.pointee_const == b.pointee_const;
    case SYM_TYPE_REF_ARRAY:
        return a.scalar == b.scalar && a.array_length == b.array_length;
    }
    return 0;
}
int sym_type_ref_is_pointer(SymTypeRef type){
    return type.kind == SYM_TYPE_REF_POINTER;
}
int sym_type_ref_is_array(SymTypeRef type){
    return type.kind == SYM_TYPE_REF_ARRAY;
}
void sym_type_ref_format(SymTypeRef type, char *buffer, size_t capacity){
    if (!buffer || !capacity)
        return;
    switch (type.kind){
    case SYM_TYPE_REF_SCALAR:
        snprintf(buffer, capacity, "%s", sym_type_name(type.scalar));
        return;
    case SYM_TYPE_REF_POINTER:
        snprintf(buffer, capacity, "*%s%s", type.pointee_const ? "const " : "", sym_type_name(type.scalar));
        return;
    case SYM_TYPE_REF_ARRAY:
        snprintf(buffer, capacity, "[%s; %zu]", sym_type_name(type.scalar), type.array_length);
        return;
    case SYM_TYPE_REF_NULL:
        snprintf(buffer, capacity, "null");
        return;
    }
}
