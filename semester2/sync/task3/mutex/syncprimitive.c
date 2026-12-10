#include "../syncprimitive.h"

int init(SyncPrimitive *sp) {
    return pthread_mutex_init(&sp->lock_m, NULL);
}

int lock(SyncPrimitive *sp, int is_read) {
    return pthread_mutex_lock(&sp->lock_m);
}

int unlock(SyncPrimitive *sp) {
    return pthread_mutex_unlock(&sp->lock_m);
}

int destroy(SyncPrimitive *sp) {
    return pthread_mutex_destroy(&sp->lock_m);
}