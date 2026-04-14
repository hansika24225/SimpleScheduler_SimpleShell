#include "dummy_main.h"
#include <stdio.h>
int fib(int n) { return (n <= 1) ? n : fib(n-1) + fib(n-2); }
int main(int argc, char *argv[]) {
    int n = 15;
    printf("Job %d: fib(%d) = %d\n", getpid(), n, fib(n));
    return 0;
}

