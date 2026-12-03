#pragma once
#include <pthread.h>

typedef struct SyncPrimitive {
    pthread_spinlock_t lock_sp;
    pthread_mutex_t lock_m;
    pthread_rwlock_t lock_rw;
} SyncPrimitive;

int init(SyncPrimitive *sp);
int lock(SyncPrimitive *sp);
int unlock(SyncPrimitive *sp);
int destroy(SyncPrimitive *sp);


