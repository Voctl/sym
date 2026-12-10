#include <stdio.h>
static double c;
static double inc(void) { c += 1; return c; }
int main(void) { double acc = 0; for (double i = 0; i < 500000; i++) acc += inc(); printf("%.17g\n", acc); return 0; }
