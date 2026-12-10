#pragma once

#include <pthread.h>

enum {
    LOCK_WRITE = 0,
    LOCK_READ  = 1
};

typedef struct SyncPrimitive {
    pthread_spinlock_t lock_sp;
    pthread_mutex_t lock_m;
    pthread_rwlock_t lock_rw;
} SyncPrimitive;

int init(SyncPrimitive *sp);
int lock(SyncPrimitive *sp, int is_read);
int unlock(SyncPrimitive *sp);
int destroy(SyncPrimitive *sp);