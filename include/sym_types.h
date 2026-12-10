/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SYM_TYPES_H
#define SYM_TYPES_H
#include <stddef.h>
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
#endif
