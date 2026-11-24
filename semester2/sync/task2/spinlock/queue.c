#define _GNU_SOURCE
#include <pthread.h>
#include <assert.h>
#include <sys/resource.h>  // getrusage(), struct rusage
#include <time.h>          // clock_gettime(), struct timespec

#include "../queue.h"


void *qmonitor(void *arg) {
	queue_t *q = arg;
    struct timespec start, prev, now;
    struct rusage ru_start, ru_prev, ru_now;

    printf("qmonitor: [%d %d %d]\n", getpid(), getppid(), gettid());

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

        double dt = (now.tv_sec - prev.tv_sec) + (now.tv_nsec - prev.tv_nsec) / 1e9;

        double elapsed = (now.tv_sec - start.tv_sec) + (now.tv_nsec - start.tv_nsec) / 1e9;

        double user = (ru_now.ru_utime.tv_sec - ru_prev.ru_utime.tv_sec)
                    + (ru_now.ru_utime.tv_usec - ru_prev.ru_utime.tv_usec) / 1e6;

        double sys = (ru_now.ru_stime.tv_sec - ru_prev.ru_stime.tv_sec)
                   + (ru_now.ru_stime.tv_usec - ru_prev.ru_stime.tv_usec) / 1e6;

        double user_total = (ru_now.ru_utime.tv_sec - ru_start.ru_utime.tv_sec)
                          + (ru_now.ru_utime.tv_usec - ru_start.ru_utime.tv_usec) / 1e6;

        double sys_total = (ru_now.ru_stime.tv_sec - ru_start.ru_stime.tv_sec)
                         + (ru_now.ru_stime.tv_usec - ru_start.ru_stime.tv_usec) / 1e6;

        printf("perf: elapsed=%.3fs interval=%.3fs "
               "user=%.6fs sys=%.6fs cpu=%.1f%% "
               "user_total=%.6fs sys_total=%.6fs cpu_avg=%.1f%%\n",
               elapsed, dt, user, sys, 100.0 * (user + sys) / dt,
               user_total, sys_total, 100.0 * (user_total + sys_total) / elapsed);

        queue_print_stats(q);
        fflush(stdout);

        prev = now;
        ru_prev = ru_now;
    }

	return NULL;
}

queue_t* queue_init(int max_count) {
	int err;

	queue_t *q = malloc(sizeof(queue_t));
	if (!q) {
		printf("Cannot allocate memory for a queue\n");
		abort();
	}

	q->first = NULL;
	q->last = NULL;
	q->max_count = max_count;
	q->count = 0;

	q->add_attempts = q->get_attempts = 0;
	q->add_count = q->get_count = 0;

	pthread_mutex_init(&q->mutex, NULL);
	pthread_cond_init(&q->cond, NULL);
	pthread_spin_init(&q->spinlock, 0);
	sem_init(&q->sem, 0, 0);

	err = pthread_create(&q->qmonitor_tid, NULL, qmonitor, q);
	if (err) {
		printf("queue_init: pthread_create() failed: %s\n", strerror(err));
		abort();
	}

	return q;
}

void queue_destroy(queue_t *q)
{
	if (q == NULL)
		return;

	int err = pthread_cancel(q->qmonitor_tid);
	if (err != 0) {
		fprintf(stderr, "queue_destroy: pthread_cancel() failed: %s\n",
				strerror(err));
		abort();
	}

	err = pthread_join(q->qmonitor_tid, NULL);
	if (err != 0) {
		fprintf(stderr, "queue_destroy: pthread_join() failed: %s\n",
				strerror(err));
		abort();
	}

	qnode_t *node = q->first;
	while (node != NULL) {
		qnode_t *next = node->next;
		free(node);
		node = next;
	}

	pthread_mutex_destroy(&q->mutex);
	pthread_spin_destroy(&q->spinlock);
	pthread_cond_destroy(&q->cond);
	sem_destroy(&q->sem);

	free(q);
}

int queue_add(queue_t *q, int val) {
	pthread_spin_lock(&q->spinlock);
	q->add_attempts++;

	assert(q->count <= q->max_count);

	if (q->count == q->max_count) {
		pthread_spin_unlock(&q->spinlock);
		return 0;
	}

	qnode_t *new = malloc(sizeof(qnode_t));
	if (!new) {
		printf("Cannot allocate memory for new node\n");
		abort();
	}

	new->val = val;
	new->next = NULL;

	if (!q->first)
		q->first = q->last = new;
	else {
		q->last->next = new;
		q->last = q->last->next;
	}


	q->count++;
	q->add_count++;
	pthread_spin_unlock(&q->spinlock);

	return 1;
}

int queue_get(queue_t *q, int *val) {
	pthread_spin_lock(&q->spinlock);
	q->get_attempts++;

	if (q->count == 0) {
		pthread_spin_unlock(&q->spinlock);
		return 0;
	}

	assert(q->count >= 0);

	qnode_t *tmp = q->first;
	*val = tmp->val;
	q->first = tmp->next;
	if (q->first == NULL)
		q->last = NULL;

	q->count--;
	q->get_count++;
	pthread_spin_unlock(&q->spinlock);

	free(tmp);

	return 1;
}

void queue_print_stats(queue_t *q){
	pthread_spin_lock(&q->spinlock);

	int count = q->count;
	long add_attempts = q->add_attempts;
	long get_attempts = q->get_attempts;
	long add_count = q->add_count;
	long get_count = q->get_count;

	pthread_spin_unlock(&q->spinlock);

	printf("queue stats: current size %d; attempts: (%ld %ld %ld); counts (%ld %ld %ld)\n",
		   count,
		   add_attempts, get_attempts, add_attempts - get_attempts,
		   add_count, get_count, add_count -get_count);
}

