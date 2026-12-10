/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef ENVIRONMENT_H
#define ENVIRONMENT_H
#include <stddef.h>
#include "ast.h"
#include <stdint.h>
typedef struct Environment Environment;
typedef struct {
    char *name;
    double value;
    int64_t ivalue;
    int is_int;
    int is_bool;
} EnvEntry;
typedef struct {
    char *name;
    char **parameters;
    size_t parameter_count;
    SymType *parameter_types;
    SymType return_type;
    Stmt *body;
    const Environment *closure;
} FunctionEntry;
struct Environment {
    EnvEntry *entries;
    size_t count;
    size_t capacity;
    FunctionEntry *functions;
    size_t function_count;
    size_t function_capacity;
    const Environment *parent;
};
void environment_init(Environment *env);
void environment_init_scope(Environment *env, const Environment *parent);
void environment_free(Environment *env);
int environment_set(Environment *env, const char *name, double value);
int environment_assign(Environment *env, const char *name, double value);
int environment_get(const Environment *env, const char *name, double *value);
int environment_set_function(Environment *env, const char *name, char *const *parameters, size_t parameter_count, const Stmt *body);
int environment_set_function_typed(Environment *env, const char *name, char *const *parameters, const SymType *parameter_types, size_t parameter_count, SymType return_type, const Stmt *body);
int environment_set_int(Environment *env, const char *name, int64_t value);
int environment_assign_int(Environment *env, const char *name, int64_t value);
int environment_is_int_var(const Environment *env, const char *name);
int environment_set_bool(Environment *env, const char *name, int value);
int environment_assign_bool(Environment *env, const char *name, int value);
int environment_is_bool_var(const Environment *env, const char *name);
const FunctionEntry *environment_get_function(const Environment *env, const char *name);
#endif
