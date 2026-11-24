#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "uthread/uthread.h"
#include "uthread/uscheduler.h"

void *loop_a(void *arg) {
    const char *name = arg;

    for (unsigned i = 0; ; ++i) {
        printf("%s: iteration %u\n", name, i);
        sleep(10);
        uthread_yield();
    }
}

void *loop_b(void *arg) {
    const char *name = arg;

    for (unsigned i = 0; ; ++i) {
        printf("%s: iteration %u\n", name, i);
        sleep(10);
        uthread_yield();
    }
}

void *simple_a(void *arg) {
    const char *name = arg;
    printf("%s: done\n", name);
    return NULL;
}

void *simple_b(void *arg) {
    const char *name = arg;
    printf("%s: done\n", name);
    return NULL;
}

/*
 *  gcc -c -fPIC uthread/uthread.c -o uthread.o
 *  gcc -c -fPIC uthread/uscheduler.c -o uscheduler.o
 *  gcc -shared -o libmyuthread.so uscheduler.o uthread.o
 *  gcc -o thread -L. -lmyuthread main.c
 *  export LD_LIBRARY_PATH=.
 *
 */

int main(void){
    uthread_t a, b, c, d;

    if (uthread_create(&a, loop_a, "U1") == -1 ||
        uthread_create(&b, loop_b, "U2") == -1 ||
        uthread_create(&c, simple_a, "U3") == -1 ||
        uthread_create(&d, simple_b, "U4") == -1) {
        perror("uthread_create");
        return 1;
    }

    scheduler_run();

    printf("main: done");
    return EXIT_SUCCESS;
}