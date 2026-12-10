#include "../syncprimitive.h"

int init(SyncPrimitive *sp) {
    return pthread_rwlock_init(&sp->lock_rw, NULL);
}

int lock(SyncPrimitive *sp, int is_read) {
    if (is_read) {
        return pthread_rwlock_rdlock(&sp->lock_rw);
    }

    return pthread_rwlock_wrlock(&sp->lock_rw);
}

int unlock(SyncPrimitive *sp) {
    return pthread_rwlock_unlock(&sp->lock_rw);
}

int destroy(SyncPrimitive *sp) {
    return pthread_rwlock_destroy(&sp->lock_rw);
}