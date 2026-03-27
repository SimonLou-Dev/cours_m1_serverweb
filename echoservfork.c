#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <signal.h>

#define PORT 9000
#define BUFSZ 4096

void echo_send(int fd, const char *buf, ssize_t n, const char *ip, int port)
{
    send(fd, buf, n, 0);
    printf("  send -> %s:%d [%zd bytes]\n", ip, port, n);
}

void handle_client(int fd, struct sockaddr_in *addr)
{
    char ip[INET_ADDRSTRLEN];
    char buf[BUFSZ];
    ssize_t n;

    inet_ntop(AF_INET, &addr->sin_addr, ip, sizeof(ip));
    int port = ntohs(addr->sin_port);

    printf("[+] %s:%d (pid %d)\n", ip, port, getpid());

    while ((n = recv(fd, buf, sizeof(buf) - 1, 0)) > 0)
    {
        buf[n] = '\0';
        printf("  recv <- %s:%d %s", ip, port, buf);
        echo_send(fd, buf, n, ip, port);
    }

    printf("[-] %s:%d (pid %d)\n", ip, port, getpid());
    close(fd);
}

int main(void)
{
    int sfd, opt = 1;
    struct sockaddr_in sa = {
        .sin_family = AF_INET,
        .sin_addr.s_addr = INADDR_ANY,
        .sin_port = htons(PORT)};

    // Evite les processus zombies : ignore SIGCHLD
    signal(SIGCHLD, SIG_IGN);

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
        struct sockaddr_in ca;
        socklen_t cl = sizeof(ca);
        int cfd = accept(sfd, (struct sockaddr *)&ca, &cl);
        if (cfd < 0)
        {
            perror("accept");
            continue;
        }

        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork");
            close(cfd);
        }
        else if (pid == 0)
        {
            close(sfd);
            handle_client(cfd, &ca);
            _exit(0);
        }
        else
        {
            close(cfd);
        }
    }
}