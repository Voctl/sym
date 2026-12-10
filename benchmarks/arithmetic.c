#include <stdio.h>
int main(void) { double acc = 0; for (double i = 1; i <= 2000000; i++) acc += i * 1.5 + i * i * 0.001; printf("%.17g\n", acc); return 0; }
