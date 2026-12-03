#pragma once

typedef struct my_mutex {
    int lock;
} mymutex_t;

int mymutex_init(mymutex_t *mutex);
int mymutex_lock(mymutex_t *mutex);
int mymutex_unlock(mymutex_t *mutex);
void mymutex_destroy(mymutex_t *mutex);