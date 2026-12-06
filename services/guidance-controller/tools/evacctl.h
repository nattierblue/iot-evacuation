#ifndef EVACCTL_H
#define EVACCTL_H

#include <stdio.h>

#include "config/config.h"

extern Config cfg;
int need_admin(void);
int load_site(void);

extern FILE* node_in;
extern int node_fd;
int node_connect(int quiet);
int node_ask(const char* line, char* answer, size_t n);

int site_test(const char* what);

#endif
