/*
 * Copyright (c) 2026, Voctl
 * SPDX-License-Identifier: BSD-2-Clause
 */
#include <math.h>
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
