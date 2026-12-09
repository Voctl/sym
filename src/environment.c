/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "environment.h"
void environment_init(Environment *env){
    env->entries = NULL;
    env->count = 0;
    env->capacity = 0;
}
void environment_free(Environment *env){
    for (size_t i = 0; i < env->count; i++)
        free(env->entries[i].name);
    free(env->entries);
    environment_init(env);
}
int environment_set(Environment *env, const char *name, double value){
    for (size_t i = 0; i < env->count; i++){
        if (strcmp(env->entries[i].name, name) == 0){
            env->entries[i].value = value;
            return 1;
        }
    }
    char *copy = malloc(strlen(name) + 1);
    if (!copy)
        return 0;
    strcpy(copy, name);
    if (env->count == env->capacity){
        size_t capacity = env->capacity ? env->capacity * 2 : 8;
        if (capacity < env->capacity || capacity > SIZE_MAX / sizeof(EnvEntry)){
            free(copy);
            return 0;
        }
        EnvEntry *entries = realloc(env->entries, capacity * sizeof(EnvEntry));
        if (!entries){
            free(copy);
            return 0;
        }
        env->entries = entries;
        env->capacity = capacity;
    }
    env->entries[env->count].name = copy;
    env->entries[env->count].value = value;
    env->count++;
    return 1;
}
int environment_get(const Environment *env, const char *name, double *value){
    if (!env || !name || !value)
        return 0;
    for (size_t i = 0; i < env->count; i++){
        if (strcmp(env->entries[i].name, name) == 0){
            *value = env->entries[i].value;
            return 1;
        }
    }
    return 0;
}
