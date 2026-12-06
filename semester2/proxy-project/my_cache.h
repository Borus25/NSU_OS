#pragma once

#include <stddef.h>

int cache_init();
int cache_get(char *url, char *out, size_t capacity, size_t *out_len);
int cache_put(char *url, char *response, size_t response_len);
