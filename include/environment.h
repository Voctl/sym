/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef ENVIRONMENT_H
#define ENVIRONMENT_H
#include <stddef.h>
#include "ast.h"
typedef struct Environment Environment;
typedef struct {
    char *name;
    double value;
} EnvEntry;
typedef struct {
    char *name;
    char **parameters;
    size_t parameter_count;
    Expr *body;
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
int environment_set_function(Environment *env, const char *name, char *const *parameters, size_t parameter_count, const Expr *body);
const FunctionEntry *environment_get_function(const Environment *env, const char *name);
#endif
