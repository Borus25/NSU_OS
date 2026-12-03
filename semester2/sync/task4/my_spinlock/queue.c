#define _GNU_SOURCE
#include <pthread.h>
#include <assert.h>
#include <sys/resource.h>

#include "../queue.h"

#include <unistd.h>


void *qmonitor(void *arg) {
	queue_t *q = arg;

    printf("qmonitor: [%d %d %d]\n", getpid(), getppid(), gettid());

    for (;;) {
        sleep(1);

        queue_print_stats(q);
    }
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

	// mymutex_init(&q->mutex);
	myspinlock_init(&q->spinlock);

	err = pthread_create(&q->qmonitor_tid, NULL, qmonitor, q);
	if (err) {
		printf("queue_init: pthread_create() failed: %s\n", strerror(err));
		abort();
	}

	return q;
}

void queue_destroy(queue_t *q) {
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

	myspinlock_destroy(&q->spinlock);
	// mymutex_destroy(&q->mutex);

	free(q);
}

int queue_add(queue_t *q, int val) {
	myspinlock_lock(&q->spinlock);
	q->add_attempts++;

	assert(q->count <= q->max_count);

	if (q->count == q->max_count) {
		myspinlock_unlock(&q->spinlock);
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
	myspinlock_unlock(&q->spinlock);

	return 1;
}

int queue_get(queue_t *q, int *val) {
	myspinlock_lock(&q->spinlock);
	q->get_attempts++;

	if (q->count == 0) {
		myspinlock_unlock(&q->spinlock);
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
	myspinlock_unlock(&q->spinlock);

	free(tmp);

	return 1;
}

void queue_print_stats(queue_t *q) {
	myspinlock_lock(&q->spinlock);

	int count = q->count;
	long add_attempts = q->add_attempts;
	long get_attempts = q->get_attempts;
	long add_count = q->add_count;
	long get_count = q->get_count;

	myspinlock_unlock(&q->spinlock);

	printf("queue stats: current size %d; attempts: (%ld %ld %ld); counts (%ld %ld %ld)\n",
		   count,
		   add_attempts, get_attempts, add_attempts - get_attempts,
		   add_count, get_count, add_count -get_count);
}

