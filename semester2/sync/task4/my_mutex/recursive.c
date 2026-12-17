#include "my_mutex.h"
#include <stdio.h>

static mymutex_t mutex;
static int balance = 100;

int deposit(int amount) {
    int rc = mymutex_lock(&mutex);
    if (rc != 0) {
        return rc;
    }

    balance += amount;
    return mymutex_unlock(&mutex);
}

int main(void) {
    if (mymutex_init(&mutex, MYMUTEX_RECURSIVE) != 0 || mymutex_lock(&mutex) != 0) {
        return 1;
    }

    int rc = deposit(20);
    if (rc == 0) {
        rc = deposit(30);
    }

    printf("Баланс: %d\n", balance);  // 150 при успехе.
    int unlock_rc = mymutex_unlock(&mutex);
    return rc != 0 || unlock_rc != 0;
}