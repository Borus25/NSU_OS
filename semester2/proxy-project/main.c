#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <signal.h>

#include "my_cache.h"

#define PROXY_PORT 8080
#define LOOPBACK_ADDR "127.0.0.1"
#define MSG_MAXSIZE 33000
#define URL_MAXSIZE 1024

typedef struct {
    char method[11];
    char url[URL_MAXSIZE + 1];
    char version[11];
} http_request_t;

typedef struct clientArgs {
    int client_fd;
} clientArgs_t;

typedef struct parsed_http_url {
    char host[256];
    int port;
    char authority[300];
    char target[URL_MAXSIZE + 1];
} parsed_http_url_t;

typedef struct {
    parsed_http_url_t *url;
    char *cache_key;
    const char *request;
    size_t request_len;
    char *response;
    size_t response_capacity;
    int response_len;
} load_job_t;

int read_headers(int fd, char* buffer, size_t max_size, size_t* header_len) {
    int bytes_read = 0;

    while (bytes_read < max_size) {
        int n = read(fd, buffer + bytes_read, max_size - bytes_read - 1);
        if (n == 0) {
            break;
        }

        bytes_read += n;
        buffer[bytes_read] = '\0';

        char* request_end = strstr(buffer, "\r\n\r\n");
        if (request_end != NULL) {
            *header_len = (request_end - buffer) + 4;
            return bytes_read;
        }
    }

    printf("fd=%d: request headers too large\n", fd);
    return -1;
}

int parse_first_line(char *buffer, http_request_t *req) {
    char *end = strstr(buffer, "\r\n");
    if (end == NULL) {
        return -1;
    }
    *end = '\0';

    int fields = sscanf(buffer, "%10s %1024s %10s", req->method, req->url, req->version);

    *end = '\r';

    // я не знаю какие http-методы обрабатывать нужно (кроме GET), поэтому пока только GET
    if (fields != 3 || strcmp(req->method, "GET") != 0 || strncmp(req->url, "http://", 7) != 0) {
        return -1;
    }

    return 0;
}

int parse_http_url(char* url, parsed_http_url_t* out) {
    char* start = url + 7; // + sizeof("http://")
    char *end = start + strcspn(start, "/?");

    char* start_port = memchr(start, ':', end - start);
    const char *host_end = start_port != NULL ? start_port : end;

    for (const char *p = start; p < host_end; ++p) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
              (*p >= '0' && *p <= '9') || *p == '.' || *p == '-')) {
            return -1;
        }
    }

    int port = 80;
    if (start_port != NULL) {
        port = 0;
        for (const char *p = start_port + 1; p < end; ++p) {
            if (*p < '0' || *p > '9') {
                return -1;
            }
            port = port * 10 + (*p - '0');
            if (port > 65535) {
                return -1;
            }
        }
        if (port == 0) {
            return -1;
        }
    }

    memcpy(out->authority, start, end - start);
    out->authority[end - start] = '\0';
    memcpy(out->host, start, host_end - start);
    out->host[host_end - start] = '\0';
    out->port = port;

    int n = snprintf(out->target, URL_MAXSIZE + 1, "%s%s", *end == '/' ? "" : "/", end);

    return n >= 0 && n < URL_MAXSIZE + 1 ? 0 : -1;
}

int connect_to_server(char* host, int port) {
    char service[6];
    snprintf(service, sizeof(service), "%d", port);

    struct addrinfo hints = {
        .ai_family = AF_UNSPEC,
        .ai_socktype = SOCK_STREAM,
        .ai_protocol = IPPROTO_TCP,
    };

    struct addrinfo *addresses;
    int err = getaddrinfo(host, service, &hints, &addresses);
    if (err != 0) {
        printf("getaddrinfo(%s, %s): %s\n", host, service, gai_strerror(err));
        return -1;
    }

    int server_fd = -1;
    for (struct addrinfo *addr = addresses; addr != NULL; addr = addr->ai_next) {
        int fd = socket(addr->ai_family, addr->ai_socktype, addr->ai_protocol);
        if (fd < 0) {
            perror("server socket");
            continue;
        }

        if (connect(fd, addr->ai_addr, addr->ai_addrlen) == 0) {
            server_fd = fd;
            break;
        }

        perror("server connect");
        close(fd);
    }

    freeaddrinfo(addresses);
    return server_fd;
}

int send_all(int fd, const char *buffer, size_t len) {
    size_t written_bytes = 0;

    while (written_bytes < len) {
        int n = write(fd, buffer + written_bytes, len - written_bytes);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("origin send");
            return -1;
        }
        if (n == 0) {
            printf("fd=%d: send made no progress\n", fd);
            return -1;
        }

        written_bytes += n;
    }

    return 0;
}

int receive_response(int fd, char *buffer, size_t len) {
    size_t bytes_read = 0;

    while (bytes_read < len) {
        int n = read(fd, buffer + bytes_read, len - bytes_read);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("read upstream response");
            return -1;
        }
        if (n == 0) {
            return bytes_read;
        }

        bytes_read += n;
    }

    printf("upstream response filled the %zu-byte buffer before EOF\n", len);
    return -1;
}

void* loader_func(void *arg) {
    load_job_t *job = arg;

    int server_fd = connect_to_server(job->url->host, job->url->port);
    if (server_fd < 0) {
        return NULL;
    }

    if (send_all(server_fd, job->request, job->request_len) < 0) {
        close(server_fd);
        return NULL;
    }

    int n = receive_response(server_fd, job->response, job->response_capacity);
    close(server_fd);
    if (n <= 0) {
        return NULL;
    }

    job->response_len = n;

    char* ok = "HTTP/1.0 200 ";
    size_t len = n;

    if (len < sizeof(ok) - 1 || memcmp(job->response, ok, sizeof(ok) - 1) != 0) {
        return NULL;
    }

    if (cache_put(job->cache_key, job->response, len) == 1) {
        printf("cache STORE: %s (%zu bytes)\n", job->cache_key, len);
    }

    return NULL;
}

void* worker_func(void* arg) {
    clientArgs_t* clientArgs = arg;
    size_t capacity = MSG_MAXSIZE;
    char *buffer = malloc(capacity);
    char *upstream;
    size_t header_len;
    size_t response_len = 0;
    http_request_t req;
    parsed_http_url_t parsed_http_url;

    int bytes_read = read_headers(clientArgs->client_fd, buffer, capacity, &header_len);
    if (bytes_read == -1) {
        perror("read_headers: dont read headers");
        free(buffer);
        close(clientArgs->client_fd);
        free(clientArgs);
        return NULL;
    }

    if (parse_first_line(buffer, &req) < 0) {
        printf("fd=%d: unsupported or malformed request line\n", clientArgs->client_fd);
        free(buffer);
        close(clientArgs->client_fd);
        free(clientArgs);
        return NULL;
    }

    if (parse_http_url(req.url, &parsed_http_url) < 0) {
        printf("fd=%d: unsupported URL: %s\n", clientArgs->client_fd, req.url);
        free(buffer);
        close(clientArgs->client_fd);
        free(clientArgs);
        return NULL;
    }

    if (cache_get(req.url, buffer, capacity, &response_len) == 1) {
        printf("fd=%d: cache HIT\n", clientArgs->client_fd);
    } else {
        printf("fd=%d: cache MISS\n", clientArgs->client_fd);

        upstream = malloc(capacity);
        if (upstream == NULL) {
            perror("malloc upstream");
            free(upstream);
            free(buffer);
            return NULL;
        }

        int request_len = snprintf(upstream, capacity,
            "GET %s HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",
            parsed_http_url.target, parsed_http_url.authority);

        load_job_t job = {
            .url = &parsed_http_url,
            .cache_key = req.url,
            .request = upstream,
            .request_len = request_len,
            .response = buffer,
            .response_capacity = capacity,
            .response_len = -1,
        };

        pthread_t loader;
        int err = pthread_create(&loader, NULL, loader_func, &job);
        if (err != 0) {
            printf("pthread_create(loader): %s\n", strerror(err));
            free(buffer);
            close(clientArgs->client_fd);
            free(clientArgs);
            return NULL;
        }

        err = pthread_join(loader, NULL);
        if (err != 0) {
            printf("pthread_join(loader): %s\n", strerror(err));
            abort();
        }

        free(upstream);

        if (job.response_len <= 0) {
            printf("fd=%d: upstream returned no usable response\n", clientArgs->client_fd);
            free(buffer);
            close(clientArgs->client_fd);
            free(clientArgs);
            return NULL;
        }

        response_len = job.response_len;
    }

    if (send_all(clientArgs->client_fd, buffer, response_len) < 0) {
        printf("fd=%d: failed to forward response\n", clientArgs->client_fd);
    }

    printf("Close normally client fd %d\n", clientArgs->client_fd);
    free(buffer);
    close(clientArgs->client_fd);
    free(clientArgs);

    return NULL;
}

int main() {
    struct sigaction sa = { .sa_handler = SIG_IGN };
    sigemptyset(&sa.sa_mask);

    if (sigaction(SIGPIPE, &sa, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    cache_init();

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