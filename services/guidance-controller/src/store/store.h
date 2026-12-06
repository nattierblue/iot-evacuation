#ifndef STORE_H
#define STORE_H

#include <stdio.h>

#include "config/config.h"
#include "route/route.h"

#ifdef EVAC_ROOT
#define DEFAULT_DB EVAC_ROOT "/services/guidance-controller/evac.db"
#else
#define DEFAULT_DB "evac.db"
#endif

int store_open(const char* path);
void store_close(void);
int store_open_read(const char* path);

void store_save_admin(const Hazards* h);
void store_load_admin(Hazards* h, const Layout* l);
void store_set_fire(const char* point, int on);
int store_get_fire(const char* point);

typedef struct {
    char seen_at[24];
    char tested_at[24];
    char result[8];
    char note[64];
} TestRecord;
void store_test_seen(const Config* c, const char* id);
void store_test_result(const Config* c, const char* id, int ok, const char* note);
int store_test_get(const Config* c, const char* id, TestRecord* rec);
void store_test_count(const Config* c, int* total, int* ok, int* bad);

int store_run_begin(char* prev_start, size_t n);
void store_run_phase(int id, const char* phase);
void store_run_end(int id, const char* reason);

void store_add_event(const char* msg, const char* points, const char* guides);
typedef void (*EventRow)(const char* at, const char* msg, const char* points, const char* guides, void* arg);
int store_events(int limit, const char* filter, EventRow row, void* arg);

#endif
