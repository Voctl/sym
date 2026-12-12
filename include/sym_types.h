/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SYM_TYPES_H
#define SYM_TYPES_H
#include <stddef.h>
#include <stdint.h>
/*
 * Built-in types of the statically typed language. The set is fixed
 * by the language design (docs/language-design.md); user-defined
 * aggregate types are layered on top of this enumeration in later
 * increments. SYM_TYPE_INVALID marks the absence of an annotation,
 * so a zero-initialized AST node means "no annotation written".
 */
typedef enum {
    SYM_TYPE_INVALID = -1,
    SYM_TYPE_VOID,
    SYM_TYPE_BOOL,
    SYM_TYPE_I8,
    SYM_TYPE_I16,
    SYM_TYPE_I32,
    SYM_TYPE_I64,
    SYM_TYPE_U8,
    SYM_TYPE_U16,
    SYM_TYPE_U32,
    SYM_TYPE_U64,
    SYM_TYPE_F32,
    SYM_TYPE_F64,
    SYM_TYPE_CHAR
} SymType;
const char *sym_type_name(SymType type);
SymType sym_type_from_name(const char *name, size_t length);
int sym_type_is_integer(SymType type);
int sym_type_is_signed(SymType type);
int sym_type_is_float(SymType type);
size_t sym_type_size(SymType type);
size_t sym_type_alignment(SymType type);
/* Only i64 and f64 (and the legacy unannotated f64) are lowered by
 * the native backend in the current increment; every other built-in
 * type is recognized by the parser and the type checker and then
 * rejected with an explicit diagnostic instead of being silently
 * approximated. */
int sym_type_lowering_supported(SymType type);
const char *sym_type_status_note(SymType type);
/*
 * Referential types. A pointer type names a scalar pointee and
 * whether the pointee may be written through it (`*T` may,
 * `*const T` may not). An array type names a scalar element type
 * and a compile-time length. Pointers to pointers and arrays of
 * pointers are not part of this increment; the checker rejects
 * them with a diagnostic. The null type is the type of the `null`
 * literal and is compatible with every pointer type.
 */
typedef enum {
    SYM_TYPE_REF_SCALAR,
    SYM_TYPE_REF_POINTER,
    SYM_TYPE_REF_ARRAY,
    SYM_TYPE_REF_NULL,
    SYM_TYPE_REF_NOMINAL,
    SYM_TYPE_REF_FUNC
} SymTypeRefKind;
typedef struct {
    SymTypeRefKind kind;
    SymType scalar;
    int pointee_const;
    size_t array_length;
    int nominal_id;
    int pointee_nominal;
    int elem_nominal;
} SymTypeRef;
SymTypeRef sym_type_ref_scalar(SymType type);
SymTypeRef sym_type_ref_pointer(SymType pointee, int pointee_const);
SymTypeRef sym_type_ref_array(SymType element, size_t length);
int sym_type_ref_is_invalid(SymTypeRef type);
int sym_type_ref_equal(SymTypeRef a, SymTypeRef b);
int sym_type_ref_is_pointer(SymTypeRef type);
int sym_type_ref_is_array(SymTypeRef type);
void sym_type_ref_format(SymTypeRef type, char *buffer, size_t capacity);
SymTypeRef sym_type_ref_nominal(int nominal_id);
SymTypeRef sym_type_ref_pointer_nominal(int nominal_id, int pointee_const);
SymTypeRef sym_type_ref_array_nominal(int nominal_id, size_t length);
SymTypeRef sym_type_ref_func(int signature_id);
/*
 * Function signatures for function-pointer types. A function type
 * names its parameter types, its return type, and its calling
 * convention (`extern "C"` or internal sym). Signatures are
 * interned: structurally equal signatures share one id, so type
 * equality for function types is an integer comparison. A
 * function pointer value is one machine word (a code address
 * natively), exactly like a data pointer; the kind distinction
 * exists so the checker can keep the two apart.
 */
typedef struct {
    SymTypeRef *parameters;
    size_t parameter_count;
    SymTypeRef return_type;
    int is_extern;
} SymFuncSig;
int sym_types_func_register(const SymTypeRef *parameters, size_t count, SymTypeRef return_type, int is_extern);
const SymFuncSig *sym_types_func_signature(int signature_id);
/*
 * Nominal type registry: struct, union, and enum declarations for
 * one program, keyed by stable integer ids assigned at parse time
 * (forward references create placeholder entries that the later
 * declaration fills). Layout (field offsets, size, alignment) is
 * computed here, once, and shared by every later pass. The
 * registry is reset by sym_types_reset(), which the parser calls
 * when a new program begins.
 */
typedef struct {
    char *name;
    SymTypeRef type;
    size_t offset;
    int64_t discriminant;
    /* Enum variants only: payload types in declaration order
     * (empty for unit variants and for untagged enums). */
    SymTypeRef *payload_types;
    size_t payload_count;
} SymField;
typedef struct {
    char *name;
    int is_union;
    int is_enum;
    SymType underlying;
    SymField *fields;
    size_t field_count;
    size_t size;
    size_t alignment;
    int defined;
    int duplicate;
    int layout_state;
} SymNominal;
void sym_types_reset(void);
int sym_types_find(const char *name, size_t length);
int sym_types_find_or_create(const char *name, size_t length);
const SymNominal *sym_types_nominal(int id);
int sym_types_define(int id, int is_union, int is_enum, SymType underlying,
                     SymField *fields, size_t field_count);
int sym_types_layout(int id);
int sym_type_ref_size_align(SymTypeRef type, size_t *size, size_t *alignment);
const SymField *sym_types_field(int nominal_id, const char *name, size_t length);
/*
 * System V AMD64 eightbyte classification (docs/c-interop.md).
 * Classes: 0 NO_CLASS, 1 INTEGER, 2 SSE, 3 SSEUP, 4 MEMORY.
 * classes[i] is the class of eightbyte i (only the first two are
 * meaningful for MEMORY aggregates). Returns 0 when the type has
 * no layout (incomplete or recursive by value).
 */
#define SYM_CLASS_NO_CLASS 0
#define SYM_CLASS_INTEGER 1
#define SYM_CLASS_SSE 2
#define SYM_CLASS_SSEUP 3
#define SYM_CLASS_MEMORY 4
typedef struct {
    int memory;
    int classes[2];
} SymAggClass;
int sym_types_classify(SymTypeRef type, SymAggClass *out);
/* Tagged enums (any variant carries payloads) store a word tag
 * (the discriminant) followed by the active variant's payloads
 * packed by the usual alignment rule starting at byte 8. */
int sym_types_enum_tagged(int nominal_id);
int sym_types_enum_payload_offset(int nominal_id, size_t variant_index, size_t payload_index, size_t *out_offset);
#endif
