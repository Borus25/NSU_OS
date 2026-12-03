#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <sys/types.h>
#include <unistd.h>
#include <sched.h>

#include "queue.h"

#define RED "\033[41m"
#define NOCOLOR "\033[0m"

static int reader_cpu = 1;
static int writer_cpu = 2;

void set_cpu(int n) {
	int err;
	cpu_set_t cpuset;
	pthread_t tid = pthread_self();

	CPU_ZERO(&cpuset);
	CPU_SET(n, &cpuset);

	err = pthread_setaffinity_np(tid, sizeof(cpu_set_t), &cpuset);
	if (err) {
		fprintf(stderr, "set_cpu(%d): %s\n", n, strerror(err));
		exit(EXIT_FAILURE);
	}

	printf("set_cpu: set cpu %d\n", n);
}

void *reader(void *arg) {
	int expected = 0;
	queue_t *q = (queue_t *)arg;
	printf("reader [%d %d %d]\n", getpid(), getppid(), gettid());

	set_cpu(reader_cpu);

	while (1) {
		int val = -1;
		int ok = queue_get(q, &val);
		if (!ok)
			continue;

		if (expected != val)
			printf(RED"ERROR: get value is %d but expected - %d" NOCOLOR "\n", val, expected);

		expected = val + 1;
	}

	return NULL;
}

void *writer(void *arg) {
	int i = 0;
	queue_t *q = (queue_t *)arg;
	printf("writer [%d %d %d]\n", getpid(), getppid(), gettid());

	set_cpu(writer_cpu);

	while (1) {
		int ok = queue_add(q, i);
		if (!ok)
			continue;
		i++;

		if (i % 100 == 0) {
			usleep(1);
		}
	}

	return NULL;
}

// gcc -o queue-spinlock -g -lpthread spinlock/queue.c  spinlock/queue-threads.c

int main(int argc, char **argv) {
	pthread_t tid;
	queue_t *q;
	int err;

	int values[] = {1, 1, 2, 1};
	const char *names[] = {"max_count", "reader_cpu", "writer_cpu", "yield"};
	const long min[] = {1, 0, 0, 0};
	const long max[] = {INT_MAX, CPU_SETSIZE - 1, CPU_SETSIZE - 1, 1};

	if (argc != 1 && argc != 5) {
		fprintf(stderr, "Usage: %s [max_count reader_cpu writer_cpu yield(0|1)]\n",
		        argv[0]);
		return EXIT_FAILURE;
	}
	for (int i = 1; i < argc; ++i) {
		char *end;
		errno = 0;
		long n = strtol(argv[i], &end, 10);
		if (errno || end == argv[i] || *end != '\0' ||
		    n < min[i - 1] || n > max[i - 1]) {
			fprintf(stderr, "Invalid %s: %s (expected %ld..%ld)\n",
			        names[i - 1], argv[i], min[i - 1], max[i - 1]);
			return EXIT_FAILURE;
		}
		values[i - 1] = (int)n;
	}
	reader_cpu = values[1];
	writer_cpu = values[2];
	printf("config: max_count=%d reader_cpu=%d writer_cpu=%d yield=%d\n",
	       values[0], reader_cpu, writer_cpu, values[3]);

	set_cpu(0);
	printf("main [%d %d %d]\n", getpid(), getppid(), gettid());

	q = queue_init(values[0]);

	err = pthread_create(&tid, NULL, reader, q);
	if (err) {
		printf("main: pthread_create() failed: %s\n", strerror(err));
		return -1;
	}

	if (values[3])
		sched_yield();

	err = pthread_create(&tid, NULL, writer, q);
	if (err) {
		printf("main: pthread_create() failed: %s\n", strerror(err));
		return -1;
	}

	// err = pthread_create(&tid, NULL, reader, q);
	// if (err) {
	// 	printf("main: pthread_create() failed: %s\n", strerror(err));
	// 	return -1;
	// }

	// TODO: join threads

	pthread_exit(NULL);

	return 0;
}