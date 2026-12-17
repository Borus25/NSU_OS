#include "my_cache.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_ENTRY_COUNT 16
#define CACHE_URL_CAPACITY 1024
#define CACHE_RESPONSE_CAPACITY 33000

typedef struct {
    char url[CACHE_URL_CAPACITY];
    size_t response_len;
    char response[CACHE_RESPONSE_CAPACITY];
} cache_entry_t;

static cache_entry_t* entries;
static size_t next_slot;
static pthread_mutex_t cache_mutex;

int cache_init() {
    entries = calloc(CACHE_ENTRY_COUNT, sizeof(cache_entry_t));
    if (entries == NULL) {
        return 1;
    }

    int err = pthread_mutex_init(&cache_mutex, NULL);
    if (err != 0) {
        free(entries);
        return err;
    }

    next_slot = 0;

    return 0;
}

cache_entry_t* find_entry(char *url) {
    for (size_t i = 0; i < CACHE_ENTRY_COUNT; ++i) {
        if (entries[i].response_len != 0 && strcmp(entries[i].url, url) == 0)
            return &entries[i];
    }

    return NULL;
}

int cache_get(char *url, char *out, size_t capacity, size_t *out_len) {
    pthread_mutex_lock(&cache_mutex);

    int cache_hit = 0;
    cache_entry_t *entry = find_entry(url);

    if (entry != NULL && entry->response_len <= capacity) {
        memcpy(out, entry->response, entry->response_len);
        *out_len = entry->response_len;
        cache_hit = 1;
    }

    pthread_mutex_unlock(&cache_mutex);
    return cache_hit;
}

int cache_put(char *url, char *response, size_t response_len) {
    size_t url_len = strlen(url);
    if (url_len >= CACHE_URL_CAPACITY || response_len == 0 || response_len > CACHE_RESPONSE_CAPACITY) {
        return 0;
    }

    pthread_mutex_lock(&cache_mutex);

    cache_entry_t *entry = find_entry(url);
    if (entry == NULL) {
        entry = &entries[next_slot];
        next_slot = (next_slot + 1) % CACHE_ENTRY_COUNT;
    }

    memcpy(entry->url, url, url_len + 1);
    memcpy(entry->response, response, response_len);
    entry->response_len = response_len;

    pthread_mutex_unlock(&cache_mutex);
    return 1;
}