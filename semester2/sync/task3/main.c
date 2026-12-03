#include <inttypes.h>

#include "queue.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/resource.h>
#include <time.h>

#define SWAPPER_COUNT 3

int scan_ascending = 0;
int scan_descending = 0;
int scan_equal = 0;

int swap_attempts[SWAPPER_COUNT];
int swap_count[SWAPPER_COUNT];

pthread_mutex_t counters_mutex = PTHREAD_MUTEX_INITIALIZER;

void print_stats() {
    int attempts[SWAPPER_COUNT];
    int counts[SWAPPER_COUNT];

    pthread_mutex_lock(&counters_mutex);

    int asc  = scan_ascending;
    int desc = scan_descending;
    int eq   = scan_equal;

    for (int i = 0; i < SWAPPER_COUNT; ++i) {
        attempts[i] = swap_attempts[i];
        counts[i] = swap_count[i];
    }

    pthread_mutex_unlock(&counters_mutex);

    printf("TOTAL: asc=%d desc=%d eq=%d", asc, desc, eq);
    for (int i = 0; i < SWAPPER_COUNT; ++i) {
        printf(" | swap[%d]: attempts=%d count=%d", i, attempts[i], counts[i]);
    }
    putchar('\n');
}
double wall_diff(struct timespec end, struct timespec begin) {
    return (double)(end.tv_sec - begin.tv_sec)
         + (end.tv_nsec - begin.tv_nsec) / 1e9;
}

double cpu_diff(struct timeval end, struct timeval begin) {
    return (double)(end.tv_sec - begin.tv_sec)
         + (end.tv_usec - begin.tv_usec) / 1e6;
}

void *count_monitor(void *arg) {
    (void)arg;

    struct timespec start, prev, now;
    struct rusage ru_start, ru_prev, ru_now;

    if (clock_gettime(CLOCK_MONOTONIC, &start) == -1) {
        perror("clock_gettime");
        return NULL;
    }
    if (getrusage(RUSAGE_SELF, &ru_start) == -1) {
        perror("getrusage");
        return NULL;
    }

    prev = start;
    ru_prev = ru_start;

    for (;;) {
        sleep(1);

        if (clock_gettime(CLOCK_MONOTONIC, &now) == -1) {
            perror("clock_gettime");
            return NULL;
        }
        if (getrusage(RUSAGE_SELF, &ru_now) == -1) {
            perror("getrusage");
            return NULL;
        }

        double dt = wall_diff(now, prev);
        double elapsed = wall_diff(now, start);
        if (dt <= 0.0) {
            continue;
        }

        double user = cpu_diff(ru_now.ru_utime, ru_prev.ru_utime);
        double sys  = cpu_diff(ru_now.ru_stime, ru_prev.ru_stime);

        double user_total = cpu_diff(ru_now.ru_utime, ru_start.ru_utime);
        double sys_total  = cpu_diff(ru_now.ru_stime, ru_start.ru_stime);

        printf("PERF: elapsed=%.3fs interval=%.3fs "
               "user=%.6fs sys=%.6fs cpu=%.1f%% "
               "user_total=%.6fs sys_total=%.6fs cpu_avg=%.1f%%\n",
               elapsed, dt, user, sys, 100.0 * (user + sys) / dt,
               user_total, sys_total,
               100.0 * (user_total + sys_total) / elapsed);

        print_stats();
        fflush(stdout);

        prev = now;
        ru_prev = ru_now;
    }
}

enum ScanType {
    ASCENDING,
    DESCENDING,
    EQUAL,
};

int fill_queue(LinkedList *q, long n) {
    if (q == NULL || q->head != NULL || n < 0) {
        return -1;
    }

    Node_t *tail = NULL;

    for (long i = 0; i < n; ++i) {
        Node_t *node = malloc(sizeof *node);
        if (node == NULL) {
            perror("malloc");
            return -1;
        }

        int rc = init(&node->sync);
        if (rc != 0) {
            fprintf(stderr, "init: %d\n", rc);
            free(node);
            return -1;
        }

        size_t len = 1 + (size_t) rand() % (sizeof node->str - 1);
        memset(node->str, 'a' + (int)(i % 26), len);
        node->str[len] = '\0';
        node->next = NULL;

        if (tail == NULL) {
            q->head = node;
        } else {
            tail->next = node;
        }

        tail = node;
    }

    return 0;
}

typedef struct ScanArgs {
    LinkedList *q;
    enum ScanType type;
} ScanArgs_t;

void update_counter(Node_t *curr, Node_t *next, int* counter, enum ScanType type) {
    switch (type) {
        case ASCENDING:
            *counter += strlen(curr->str) < strlen(next->str);
            break;
        case DESCENDING:
            *counter += strlen(curr->str) > strlen(next->str);
            break;
        case EQUAL:
            *counter += strlen(curr->str) == strlen(next->str);
            break;
    }
}

void* scan_pairs(void* args) {
    ScanArgs_t* scan_args = (ScanArgs_t*) args;

    int* counter;
    char *name_type;
    if (scan_args->type == ASCENDING) {
        counter = &scan_ascending;
        name_type = "ASC";
    } else if (scan_args->type == DESCENDING) {
        counter = &scan_descending;
        name_type = "DESC";
    } else {
        counter = &scan_equal;
        name_type = "EQUAL";
    }

    Node_t *current = scan_args->q->head;

    for (;;) {
        int pairs = 0;

        lock(&current->sync);

        while (current->next != NULL) {
            Node_t *next = current->next;

            lock(&next->sync);
            update_counter(current, next, &pairs, scan_args->type);
            unlock(&current->sync);

            current = next;
        }

        unlock(&current->sync);

        pthread_mutex_lock(&counters_mutex);
        int pass = ++(*counter);
        pthread_mutex_unlock(&counters_mutex);

        if (pass == 1 || pass % 1024 == 0) {
            printf("%s: iterations=%d, pairs=%d\n", name_type, pass, pairs);
        }

        current = scan_args->q->head;
    }
}

typedef struct SwapArgs {
    LinkedList *q;
    int n;
    unsigned int seed;
    int id;
} SwapArgs_t;

void *swap_pairs(void *arg) {
    const SwapArgs_t *args = arg;
    LinkedList *q = args->q;
    unsigned int seed = args->seed;
    int id = args->id;

    if (args->n < 3 || q->head == NULL) {
        return NULL;
    }

    for (;;) {
        /* Индекс prev: от 0 до n - 3. */
        int steps = (int)(rand_r(&seed) % (unsigned int)(args->n - 2));

        Node_t *prev = q->head;
        lock(&prev->sync);

        /* Идём к prev: следующий замок берём до отпускания текущего. */
        while (steps > 0) {
            Node_t *next = prev->next;
            if (next == NULL) {
                break;
            }

            lock(&next->sync);
            unlock(&prev->sync);
            prev = next;
            --steps;
        }

        Node_t *a = prev->next;
        if (a == NULL) {
            unlock(&prev->sync);
            continue;
        }
        lock(&a->sync);

        Node_t *b = a->next;
        if (b == NULL) {
            unlock(&a->sync);
            unlock(&prev->sync);
            continue;
        }
        lock(&b->sync);

        int swapped = strlen(a->str) > strlen(b->str);
        if (swapped) {
            /* prev → a → b → rest  превращается в  prev → b → a → rest */
            a->next = b->next;
            b->next = a;
            prev->next = b;
        }

        unlock(&a->sync);
        unlock(&b->sync);
        unlock(&prev->sync);

        pthread_mutex_lock(&counters_mutex);
        ++swap_attempts[id];
        if (swapped) {
            ++swap_count[id];
        }
        pthread_mutex_unlock(&counters_mutex);
    }
}

int main(void) {
    int n;
    if (scanf("%d", &n) != 1 || n <= 0) {
        return 1;
    }

    LinkedList *q = create_queue();
    if (q == NULL) {
        return 0;
    }

    srand(62);
    if (fill_queue(q, n) != 0) {
        destroy_queue(q);
        return 1;
    }

    ScanArgs_t scan_args[3];
    for (int i = 0; i < 3; ++i) {
        scan_args[i].q = q;
        scan_args[i].type = i == 0 ? ASCENDING : i == 1 ? DESCENDING : EQUAL;
    }

    pthread_t monitor_thread;
    pthread_create(&monitor_thread, NULL, count_monitor, NULL);

    pthread_t threads_for_scan[3];
    for (int i = 0; i < 3; ++i) {
        pthread_create(&threads_for_scan[i], NULL, scan_pairs, &scan_args[i]);
    }

    pthread_t threads_for_swap[3];
    SwapArgs_t swap_args[3];
    for (int i = 0; i < 3; ++i) {
        swap_args[i].q = q;
        swap_args[i].n = n;
        swap_args[i].seed = time(NULL);
        swap_args[i].id = i;

        pthread_create(&threads_for_swap[i], NULL, swap_pairs, &swap_args[i]);
    }

    for (int i = 0; i < 3; ++i) {
        pthread_join(threads_for_scan[i], NULL);
    }

    destroy_queue(q);
    return EXIT_SUCCESS;
}