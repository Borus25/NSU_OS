#include "my_mutex.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <linux/futex.h>

int futex(void* addr, int op, int expected) {
    return syscall(SYS_futex, addr, op, expected, NULL, NULL, 0);
}

int mymutex_init(mymutex_t *mutex) {
    mutex->lock = 0;
}

int mymutex_lock(mymutex_t *mutex) {
    for (;;) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&mutex->lock, &expected, 1)) {
            return 1;
        }

        int err = futex(&mutex->lock, FUTEX_WAIT, expected);
        if (err == -1 && errno != EAGAIN && errno != EINTR) {
            perror("futex wait");
            exit(EXIT_FAILURE);
        }
    }
}

int mymutex_unlock(mymutex_t *mutex) {
    atomic_store(&mutex->lock, 0);
    if (futex(&mutex->lock, FUTEX_WAKE, 1) == -1) {
        perror("futex");
        exit(1);
    }
}

void mymutex_destroy(mymutex_t *mutex) {}