#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <sys/stat.h>
#include <sys/sendfile.h>
#include <pthread.h>
#include <limits.h>
#include <signal.h>
#include <linux/limits.h>

#define PORT 8080
#define BUFSZ 4096
#define MAX_EVENTS 64
#define NUM_WORKERS 1
#define WEBROOT "./www"

// SIGINT

volatile sig_atomic_t running = 1;
int server_fd;

// File d'attente thread-safe entre acceptor et workers
typedef struct
{
    int fds[1024];
    int head, tail, count;
    pthread_mutex_t lock;
    pthread_cond_t not_empty;
} queue_t;

queue_t queue = {
    .head = 0, .tail = 0, .count = 0, .lock = PTHREAD_MUTEX_INITIALIZER, .not_empty = PTHREAD_COND_INITIALIZER};

void handle_sigint(int sig)
{
    (void)sig;
    running = 0;
    close(server_fd);
}

void queue_push(int fd)
{
    pthread_mutex_lock(&queue.lock);
    queue.fds[queue.tail] = fd;
    queue.tail = (queue.tail + 1) % 1024;
    queue.count++;
    pthread_cond_signal(&queue.not_empty);
    pthread_mutex_unlock(&queue.lock);
}

int queue_pop(void)
{
    pthread_mutex_lock(&queue.lock);
    while (queue.count == 0)
        pthread_cond_wait(&queue.not_empty, &queue.lock);
    int fd = queue.fds[queue.head];
    queue.head = (queue.head + 1) % 1024;
    queue.count--;
    pthread_mutex_unlock(&queue.lock);
    return fd;
}

const char *guess_mime(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot)
        return "application/octet-stream";
    if (strcmp(dot, ".html") == 0)
        return "text/html";
    if (strcmp(dot, ".css") == 0)
        return "text/css";
    if (strcmp(dot, ".png") == 0)
        return "image/png";
    if (strcmp(dot, ".jpg") == 0)
        return "image/jpg";
    if (strcmp(dot, ".json") == 0)
        return "application/json";
    return "application/octet-stream";
}

void send_error(int fd, int status, const char *text)
{
    char buf[256];
    int n = snprintf(buf, sizeof(buf),
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Length: %lu\r\n"
                     "Connection: close\r\n\r\n%s\n",
                     status, text, strlen(text) + 1, text);
    send(fd, buf, n, 0);
    close(fd);
}

void handle_request(int fd, const char *buf)
{

    char method[16], url_path[256];

    if (sscanf(buf, "%15s %255s", method, url_path) != 2)
    {
        send_error(fd, 400, "Bad Request");
        printf("  [worker %d] Handle malformed request, 400\n", fd);
        return;
    }
    printf("  [worker %d] Handle %s %s\n", fd, method, url_path);

    if (!strstr(method, "GET"))
    {
        send_error(fd, 405, "Method Not Allowed");
        return;
    }

    char filepath[512];
    if (strcmp(url_path, "/") == 0) // si juste / on pousse avec le index.html
        snprintf(filepath, sizeof(filepath), "%s/index.html", WEBROOT);
    else
        snprintf(filepath, sizeof(filepath), "%s%s", WEBROOT, url_path);

    char resolved[PATH_MAX];
    char resolved_root[PATH_MAX];

    // Vérifie la présence sur le disque
    if (!realpath(filepath, resolved) || !realpath(WEBROOT, resolved_root))
    {
        send_error(fd, 404, "Not Found");
        return;
    }

    // Vérifie que le fichier existe dans le webroot
    if (strncmp(resolved, resolved_root, strlen(resolved_root)) != 0)
    {
        send_error(fd, 404, "Not Found");
        return;
    }

    struct stat st;
    // Vérifie que c'est bien un fichier
    if (stat(resolved, &st) < 0 || S_ISDIR(st.st_mode))
    {
        send_error(fd, 404, "Not Found");
        return;
    }

    // V2rifie que le fichier est ouvrable
    int file_fd = open(resolved, O_RDONLY);
    if (file_fd < 0)
    {
        send_error(fd, 500, "Internal Server Error");
        return;
    }

    char header[512];
    int hlen = snprintf(header, sizeof(header),
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Type: %s\r\n"
                        "Content-Length: %ld\r\n"
                        "Connection: close\r\n\r\n",
                        guess_mime(resolved), st.st_size);

    int rc = send(fd, header, hlen, 0);
    if (rc < 0)
    {

        printf("  [worker %d] Broken pipe \n", fd);
    }
    else
    {
        int rcc = sendfile(fd, file_fd, NULL, st.st_size);
        if (rcc < 0)
        {
            printf("  [worker %d] Broken pipe \n", fd);
        }
    }

    close(file_fd);
}

// Worker thread : pop un fd, traite la requete, ferme
void *worker(void *arg)
{
    free(arg);

    for (;;)
    {
        int fd = queue_pop();
        char buf[BUFSZ];
        ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
        if (n <= 0)
        {
            close(fd);
            continue;
        }
        buf[n] = '\0';

        handle_request(fd, buf);
        close(fd);
    }
    return NULL;
}

// Acceptor thread : epoll sur le socket serveur, push les clients dans la queue
void *acceptor(void *arg)
{
    int sfd = *(int *)arg;

    int epfd = epoll_create1(0);
    struct epoll_event ev = {.events = EPOLLIN, .data.fd = sfd};
    epoll_ctl(epfd, EPOLL_CTL_ADD, sfd, &ev);

    struct epoll_event events[MAX_EVENTS];

    while (running)
    {
        int nfds = epoll_wait(epfd, events, MAX_EVENTS, 500);

        if (nfds < 0)
            break; // epoll_wait interrompu par le signal -> EINTR

        for (int i = 0; i < nfds; i++)
        {
            struct sockaddr_in ca;
            socklen_t cl = sizeof(ca);
            int cfd = accept(sfd, (struct sockaddr *)&ca, &cl);
            if (cfd < 0)
                continue;

            char ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &ca.sin_addr, ip, sizeof(ip));
            printf("[+] %s:%d -> queue\n", ip, ntohs(ca.sin_port));

            queue_push(cfd);
        }
    }

    close(epfd);
    printf("\n[!] Shutting down\n");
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

    printf("HTTP server on :%d (%d workers)\n", PORT, NUM_WORKERS);

    // Lance l'acceptor
    server_fd = sfd;
    signal(SIGINT, handle_sigint);
    signal(SIGPIPE, SIG_IGN);

    pthread_t acc_tid;
    pthread_create(&acc_tid, NULL, acceptor, &sfd);

    // Lance les workers
    for (int i = 0; i < NUM_WORKERS; i++)
    {
        int *id = malloc(sizeof(int));
        *id = i;
        pthread_t tid;
        pthread_create(&tid, NULL, worker, id);
        pthread_detach(tid);
    }

    pthread_join(acc_tid, NULL);
}