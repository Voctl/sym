/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef ENVIRONMENT_H
#define ENVIRONMENT_H
#include <stddef.h>
typedef struct {
    char *name;
    double value;
} EnvEntry;
typedef struct {
    EnvEntry *entries;
    size_t count;
    size_t capacity;
} Environment;
void environment_init(Environment *env);
void environment_free(Environment *env);
int environment_set(Environment *env, const char *name, double value);
int environment_get(const Environment *env, const char *name, double *value);
#endif
