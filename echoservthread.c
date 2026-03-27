#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>

#define PORT 9000
#define BUFSZ 4096

typedef struct
{
    int fd;
    struct sockaddr_in addr;
} client_t;

void echo_send(int fd, const char *buf, ssize_t n, const char *ip, int port)
{
    send(fd, buf, n, 0);
    printf("  send -> %s:%d [%zd bytes]\n", ip, port, n);
}

void *handle_client(void *arg)
{
    client_t *c = (client_t *)arg;
    char ip[INET_ADDRSTRLEN];
    char buf[BUFSZ];
    ssize_t n;

    inet_ntop(AF_INET, &c->addr.sin_addr, ip, sizeof(ip));
    int port = ntohs(c->addr.sin_port);

    printf("[+] %s:%d (tid %lu)\n", ip, port, pthread_self());

    while ((n = recv(c->fd, buf, sizeof(buf) - 1, 0)) > 0)
    {
        buf[n] = '\0';
        printf("  recv <- %s:%d %s", ip, port, buf);
        echo_send(c->fd, buf, n, ip, port);
    }

    printf("[-] %s:%d (tid %lu)\n", ip, port, pthread_self());
    close(c->fd);
    free(arg);
    return NULL;
}

int main(void)
{
    int sfd, opt = 1;
    struct sockaddr_in sa = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(PORT)};

    if ((sfd = socket(AF_INET, SOCK_STREAM, 0)) < 0)
        return perror("socket"), 1;

    setsockopt(sfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    if (bind(sfd, (struct sockaddr *)&sa, sizeof(sa)) < 0)
        return perror("bind"), 1;

    if (listen(sfd, 10) < 0)
        return perror("listen"), 1;

    printf("Echo server on :%d\n", PORT);

    for (;;)
    {
        client_t *c = malloc(sizeof(client_t));
        if (!c)
        {
            perror("malloc");
            continue;
        }

        socklen_t cl = sizeof(c->addr);
        c->fd = accept(sfd, (struct sockaddr *)&c->addr, &cl);
        if (c->fd < 0)
        {
            perror("accept");
            free(c);
            continue;
        }

        pthread_t tid;
        if (pthread_create(&tid, NULL, handle_client, c) != 0)
        {
            perror("pthread_create");
            close(c->fd);
            free(c);
            continue;
        }
        pthread_detach(tid);
    }
}