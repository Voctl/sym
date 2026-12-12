/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../include/sym_runtime.h"
const int sym_runtime_abi_version = SYM_RUNTIME_ABI_VERSION;
double sym_sin(double x){ return sin(x); }
double sym_cos(double x){ return cos(x); }
double sym_tan(double x){ return tan(x); }
double sym_asin(double x){ return asin(x); }
double sym_acos(double x){ return acos(x); }
double sym_atan(double x){ return atan(x); }
double sym_sqrt(double x){ return sqrt(x); }
double sym_abs(double x){ return fabs(x); }
double sym_log(double x){ return log(x); }
double sym_log10(double x){ return log10(x); }
double sym_log2(double x){ return log2(x); }
double sym_exp(double x){ return exp(x); }
double sym_floor(double x){ return floor(x); }
double sym_ceil(double x){ return ceil(x); }
double sym_round(double x){ return round(x); }
double sym_pow(double x, double y){ return pow(x, y); }
double sym_print(double x){
    printf("%.17g\n", x);
    fflush(stdout);
    return x;
}
void *sym_alloc(size_t size){
    return size ? malloc(size) : NULL;
}
void sym_free(void *pointer){
    free(pointer);
}
double sym_input(void){
    double value = 0.0;
    if (scanf("%lf", &value) != 1)
        return 0.0;
    return value;
}
