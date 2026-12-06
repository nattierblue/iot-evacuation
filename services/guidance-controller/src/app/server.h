#ifndef SERVER_H
#define SERVER_H

#include <stddef.h>

int server_open(int port);
int server_peer(int fd, char* buf, size_t n);
void server_reply(int fd, const char* text);
int server_is_local(int fd);
int server_poll(void);
void server_close(void);

#endif
