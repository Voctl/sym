#include <stdio.h>
int main(void) { double a=1,b=2,c=3,d=4; for(double i=0;i<5000000;i++){ a+=b; b+=c; c+=d; d+=a*0.001; } printf("%.17g\n", a+b+c+d); return 0; }
