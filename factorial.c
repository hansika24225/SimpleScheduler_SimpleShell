// factorial.c
#include "dummy_main.h"
#include <stdio.h>
int main(int argc, char *argv[]) {
    long n = 15;
    unsigned long long fact = 1;
    for (long i = 1; i <= n; i++) {
        fact *= i;
    }
    printf("Job %d: %ld! = %llu\n", getpid(), n, fact);
    return 0;
}

