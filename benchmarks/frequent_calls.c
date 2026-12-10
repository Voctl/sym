#include <stdio.h>
static double leaf(double x) { return x * 1.5 + 1; }
int main(void) { double acc = 0; for (double i = 1; i <= 2000000; i++) acc += leaf(i); printf("%.17g\n", acc); return 0; }
