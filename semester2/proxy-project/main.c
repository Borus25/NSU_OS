#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

#define PROXY_PORT 8080
#define LOOPBACK_ADDR "127.0.0.1"
#define REQUEST_MAXSIZE 1024 + 1

typedef struct clientArgs {
    int client_fd;
} clientArgs_t;

void* worker_func(void* arg) {
    clientArgs_t* clientArgs = arg;

    char buffer[REQUEST_MAXSIZE];
    size_t bytes_read = 0;

    while (bytes_read < REQUEST_MAXSIZE - 1) {
        size_t n = read(clientArgs->client_fd, buffer, REQUEST_MAXSIZE - bytes_read - 1);
        if (n == 0) {
            break;
        }

        buffer[n] = '\0';
        bytes_read += n;

        char* request_end = strstr(buffer, "\r\n\r\n");
        if (request_end == NULL) {
            continue;
        }

        size_t header_len = (request_end - buffer) + 4;
        printf("fd=%d: received %zu bytes of header\n", clientArgs->client_fd, header_len);
        printf("%s\n", buffer);

        // обработка заголовка и дальнейшая отправка запроса от прокси к серверу

        break;
    }

    close(clientArgs->client_fd);
    free(clientArgs);

    return NULL;
}

int main() {
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in serv_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PROXY_PORT),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };

    if (bind(listen_fd, (const struct sockaddr*)&serv_addr, sizeof(serv_addr)) == -1) {
        perror("bind");
        exit(1);
    }

    listen(listen_fd, 52);

    printf("listening to addr:port %s:%d\n", LOOPBACK_ADDR, PROXY_PORT);

    for (;;) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd == -1 && errno == EINTR) {
            continue;
        }
        if (client_fd == -1) {
            perror("accept");
            break;
        }
        printf("accepted new connection\n");

        clientArgs_t* clientArgs = malloc(sizeof(clientArgs_t));
        clientArgs->client_fd = client_fd;

        pthread_t worker_thread;
        int err = pthread_create(&worker_thread, NULL, worker_func, clientArgs);
        if (err != 0) {
            perror("pthread_create");
            exit(1);
        }

        pthread_detach(worker_thread);
    }

    printf("FAILED proxy server -> closing listening socket\n");
    close(listen_fd);
    return 1;
}