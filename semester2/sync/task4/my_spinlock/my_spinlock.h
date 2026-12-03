#pragma once

typedef struct my_spinlock {
    int lock;
} myspinlock_t;

int myspinlock_init(myspinlock_t *spinlock);
int myspinlock_lock(myspinlock_t *spinlock);
int myspinlock_unlock(myspinlock_t *spinlock);
void myspinlock_destroy(myspinlock_t *spinlock);
