#pragma once

#define MYMUTEX_NORMAL 0
#define MYMUTEX_ERRORCHECK 1
#define MYMUTEX_RECURSIVE 2

typedef struct my_mutex {
    int lock;
    int owner;
    int kind;
    int depth; // для recursive мутекса
} mymutex_t;

#define MYMUTEX_INITIALIZER {.lock = 0, .owner = 0, .kind = MYMUTEX_NORMAL}

int mymutex_init(mymutex_t *mutex, int kind);
int mymutex_lock(mymutex_t *mutex);
int mymutex_unlock(mymutex_t *mutex);
void mymutex_destroy(mymutex_t *mutex);