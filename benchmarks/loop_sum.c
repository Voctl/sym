#include <stdio.h>
int main(void) { double s = 0; for (double i = 1; i <= 20000000; i++) s += i; printf("%.17g\n", s); return 0; }
