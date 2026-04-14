// dummy
#ifndef DUMMY_MAIN_H
#define DUMMY_MAIN_H
#include <signal.h>
#include <unistd.h>

int dummy_main(int argc, char *argv[]);

int main(int argc, char *argv[]) {
    // Stop until scheduler continues this job
    raise(SIGSTOP);
    int ret = dummy_main(argc, argv);
    return ret;
}

#define main dummy_main   // rename user's main to dummy_main

#endif
