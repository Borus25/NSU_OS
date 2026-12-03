#include "queue.h"
#include "syncprimitive.h"

#include <stdlib.h>
#include <string.h>

LinkedList *create_queue(void) {
    LinkedList *q = malloc(sizeof *q);
    return q;
}

int queue_push(LinkedList *q, const char *str) {
    if (q == NULL || str == NULL) {
        return 0;
    }

    size_t len = strlen(str);
    if (len >= 100) {
        return 0;
    }

    Node_t *node = malloc(sizeof *node);
    if (node == NULL) {
        return 0;
    }

    init(&node->sync);

    memcpy(node->str, str, len + 1);
    node->next = NULL;

    Node_t **link = &q->head;
    while (*link != NULL)
        link = &(*link)->next;
    *link = node;

    return 1;
}

int queue_pop(LinkedList *q, char out[100]) {
    if (q == NULL || q->head == NULL)
        return 0;

    Node_t *node = q->head;
    q->head = node->next;

    if (out != NULL)
        memcpy(out, node->str, strlen(node->str) + 1);

    destroy(&node->sync);
    free(node);

    return 1;
}

void destroy_queue(LinkedList *q) {
    while (queue_pop(q, NULL)) {}
    free(q);
}