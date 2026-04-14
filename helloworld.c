#include "dummy_main.h"
#include <stdio.h>
int main(int argc, char *argv[]) {
    for (int i = 0; i < 5; i++) {
        printf("Hello from job %d (iteration %d)\n", getpid(), i);
        // Busy-work to simulate load
        for (volatile long j = 0; j < 10000000; j++);
    }
    return 0;
}

