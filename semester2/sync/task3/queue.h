#pragma once
#include "syncprimitive.h"

typedef struct Node {
    char str[100];
    struct Node *next;
    SyncPrimitive sync;
} Node_t;

typedef struct LinkedList {
    Node_t *head;
} LinkedList;

LinkedList *create_queue();
int queue_push(LinkedList *q, const char *str);
int queue_pop(LinkedList *q, char out[100]);
void destroy_queue(LinkedList *q);

