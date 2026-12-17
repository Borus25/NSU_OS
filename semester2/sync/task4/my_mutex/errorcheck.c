#include "my_mutex.h"
#include <stdio.h>
#include <string.h>

static mymutex_t mutex;
static int count = 3;

void print_size() {
    int rc = mymutex_lock(&mutex);
    if (rc != 0) {
        printf("print_size: %s\n", strerror(rc));
        return;
    }

    printf("Размер: %d\n", count);
    mymutex_unlock(&mutex);
}

int main(void) {
    if (mymutex_init(&mutex, MYMUTEX_ERRORCHECK) != 0 || mymutex_lock(&mutex) != 0) {
        return 1;
    }

    ++count;
    print_size();

    return mymutex_unlock(&mutex) != 0;
}