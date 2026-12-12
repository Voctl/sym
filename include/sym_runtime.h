/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#ifndef SYM_RUNTIME_H
#define SYM_RUNTIME_H
/*
 * Runtime library for sym-generated x86-64 code. Helper symbols are
 * exported with a sym_ prefix so they can never collide with the
 * system math library; instruction selection references exactly
 * these names. Implementations are thin wrappers over libm and
 * preserve libm/IEEE behavior (NaN, infinities, signed zero, errno)
 * rather than the interpreter's error statuses, which native code
 * has no channel to report yet.
 */
#define SYM_RUNTIME_ABI_VERSION 1
extern const int sym_runtime_abi_version;
double sym_sin(double x);
double sym_cos(double x);
double sym_tan(double x);
double sym_asin(double x);
double sym_acos(double x);
double sym_atan(double x);
double sym_sqrt(double x);
double sym_abs(double x);
double sym_log(double x);
double sym_log10(double x);
double sym_log2(double x);
double sym_exp(double x);
double sym_floor(double x);
double sym_ceil(double x);
double sym_round(double x);
double sym_pow(double x, double y);
double sym_print(double x);
#include <stddef.h>
void *sym_alloc(size_t size);
void sym_free(void *pointer);
double sym_input(void);
#endif
