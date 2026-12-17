#define _GNU_SOURCE

#include "my_mutex.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <linux/futex.h>

int mymutex_init(mymutex_t *mutex, int kind) {
    mutex->lock = 0;
    mutex->owner = 0;
    mutex->kind = kind;
    mutex->depth = 0;

    return 0;
}

int mymutex_lock(mymutex_t *mutex) {
    int me = gettid();

    if (mutex->kind != MYMUTEX_NORMAL) {
        if (atomic_load(&mutex->owner) == me) {
            if (mutex->kind == MYMUTEX_ERRORCHECK) {
                return EDEADLK;
            }

            if (mutex->depth == INT_MAX) {
                return EAGAIN;
            }

            mutex->depth++;

            return 0;
        }
    }

    for (;;) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&mutex->lock, &expected, 1)) {
            break;
        }

        int err = syscall(SYS_futex, &mutex->lock, FUTEX_WAIT, expected, NULL, NULL, 0);
        if (err == -1 && errno != EAGAIN && errno != EINTR) {
            return errno;
        }
    }

    mutex->depth += mutex->kind == MYMUTEX_RECURSIVE;

    if (mutex->kind == MYMUTEX_RECURSIVE || mutex->kind == MYMUTEX_ERRORCHECK) {
        atomic_store(&mutex->owner, me);
    }

    return 0;
}

int mymutex_unlock(mymutex_t *mutex) {
    int me = gettid();

    if (mutex->kind != MYMUTEX_NORMAL) {
        if (atomic_load(&mutex->owner) != me) {
            return EPERM;
        }

        if (mutex->kind == MYMUTEX_RECURSIVE) {
            mutex->depth--;

            if (mutex->depth != 0) {
                return 0;
            }
        }

        atomic_store(&mutex->owner, 0);
    }

    atomic_store(&mutex->lock, 0);
    if (syscall(SYS_futex,&mutex->lock, FUTEX_WAKE, 1) == -1) {
        perror("futex");
        exit(1);
    }

    return 0;
}

void mymutex_destroy(mymutex_t *mutex) {};