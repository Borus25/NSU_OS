#include "my_spinlock.h"

#include <stdatomic.h>

int myspinlock_init(myspinlock_t *spinlock) {
    spinlock->lock = 0;
    return 0;
}

int myspinlock_lock(myspinlock_t *spinlock) {
    for (;;) {
        int expected = 0;

        if (atomic_compare_exchange_strong(&spinlock->lock, &expected, 1)) {
            return 0;
        }
    }
}

int myspinlock_unlock(myspinlock_t *spinlock) {
    atomic_store(&spinlock->lock, 0);
    return 0;
}

void myspinlock_destroy(myspinlock_t *spinlock) {}