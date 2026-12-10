#include "../syncprimitive.h"

int init(SyncPrimitive *sp) {
    return pthread_spin_init(&sp->lock_sp, 0);
}

int lock(SyncPrimitive *sp, int is_read) {
    return pthread_spin_lock(&sp->lock_sp);
}

int unlock(SyncPrimitive *sp) {
    return pthread_spin_unlock(&sp->lock_sp);
}

int destroy(SyncPrimitive *sp) {
    return pthread_spin_destroy(&sp->lock_sp);
}