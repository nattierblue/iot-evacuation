#include "app/server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "app/command.h"
#include "app/node.h"
#include "app/screen.h"

#define MAX_CLIENTS 8

typedef struct {
    int fd;
    char buf[512];
    size_t len;
} Client;

static Client clients[MAX_CLIENTS];
static int listener = -1;

static void drop_client(Client* c) {
    command_closed(c->fd);
    close(c->fd);
    c->fd = -1;
    c->len = 0;
}

int server_open(int port) {
    for (int k = 0; k < MAX_CLIENTS; k++) {
        clients[k].fd = -1;
    }
    listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        perror("socket");
        return -1;
    }
    int yes = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(listener, (struct sockaddr*)&addr, sizeof addr) < 0) {
        perror("bind");
        return -1;
    }
    if (listen(listener, MAX_CLIENTS) < 0) {
        perror("listen");
        return -1;
    }
    return 0;
}

int server_peer(int fd, char* buf, size_t n) {
    struct sockaddr_in peer;
    socklen_t len = sizeof peer;
    if (getpeername(fd, (struct sockaddr*)&peer, &len) != 0) {
        buf[0] = '\0';
        return -1;
    }
    snprintf(buf, n, "%s", inet_ntoa(peer.sin_addr));
    return 0;
}

int server_is_local(int fd) {
    struct sockaddr_in peer;
    socklen_t len = sizeof peer;
    if (getpeername(fd, (struct sockaddr*)&peer, &len) != 0) {
        return 0;
    }
    return ntohl(peer.sin_addr.s_addr) >> 24 == 127;
}

int server_poll(void) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(listener, &fds);
    int maxfd = listener;
    for (int k = 0; k < MAX_CLIENTS; k++) {
        if (clients[k].fd >= 0) {
            FD_SET(clients[k].fd, &fds);
            if (clients[k].fd > maxfd) {
                maxfd = clients[k].fd;
            }
        }
    }
    struct timeval tv = {1, 0};
    int r = select(maxfd + 1, &fds, NULL, NULL, &tv);
    if (r < 0) {
        if (errno == EINTR) {
            return 0;
        }
        perror("select");
        return -1;
    }

    if (FD_ISSET(listener, &fds)) {
        struct sockaddr_in peer;
        socklen_t pl = sizeof peer;
        int c = accept(listener, (struct sockaddr*)&peer, &pl);
        if (c >= 0) {
            int slot = -1;
            for (int k = 0; k < MAX_CLIENTS; k++) {
                if (clients[k].fd < 0) {
                    slot = k;
                    break;
                }
            }
            if (slot < 0) {
                close(c);
            } else {
                struct timeval limit = {.tv_sec = 2, .tv_usec = 0};
                setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
                clients[slot].fd = c;
                clients[slot].len = 0;
                printf("접속: %s\n", inet_ntoa(peer.sin_addr));
                fflush(stdout);
            }
        }
    }

    for (int k = 0; k < MAX_CLIENTS; k++) {
        Client* c = &clients[k];
        if (c->fd < 0 || !FD_ISSET(c->fd, &fds)) {
            continue;
        }
        ssize_t n = recv(c->fd, c->buf + c->len, sizeof c->buf - 1 - c->len, 0);
        if (n <= 0) {
            drop_client(c);
            continue;
        }
        c->len += n;
        c->buf[c->len] = '\0';
        char *start = c->buf, *nl;
        while ((nl = strchr(start, '\n')) != NULL) {
            *nl = '\0';
            command_line(c->fd, start);
            start = nl + 1;
        }
        c->len = strlen(start);
        memmove(c->buf, start, c->len + 1);
        if (c->len >= sizeof c->buf - 1) {
            c->len = 0;
        }
    }
    return 0;
}

void server_close(void) {
    if (listener < 0) {
        return;
    }
    for (int k = 0; k < MAX_CLIENTS; k++) {
        if (clients[k].fd >= 0) {
            close(clients[k].fd);
        }
    }
    close(listener);
    listener = -1;
}

void server_reply(int fd, const char* text) {
    size_t left = strlen(text);
    while (left > 0) {
        ssize_t sent = send(fd, text, left, MSG_NOSIGNAL);
        if (sent <= 0) {
            shutdown(fd, SHUT_RDWR);
            return;
        }
        text += sent;
        left -= (size_t)sent;
    }
}
