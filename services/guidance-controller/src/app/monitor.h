#ifndef MONITOR_H
#define MONITOR_H

#include <stddef.h>
#include <time.h>

#include "config/config.h"

typedef struct {
    int point;
    int state;
    time_t last_seen;
    int lost;
    const char* cause;
    int latched;
    int waiting;
    time_t good_since;
    int unstable;
    time_t drops[MAX_DROP];
    int drop_i;
    char value[16];
} DevInfo;

extern DevInfo detector[MAX_DET];

void monitor_init(void);
int monitor_restore(void);
void monitor_tick(void);

int find_detector(const char* id);
void detector_message(int k, int state);
int recover_need(const DevInfo* d);
void detector_lost(int k, const char* cause);
int camera_message(const char* id, const char* state);

int monitor_reset_fire(int point);
void monitor_save_fires(void);

int kept_fire(int point);
int point_unstable(int point);
int monitor_all_confirmed(void);
int monitor_any_lost(void);

const char* who(int point);
const char* point_text(int point);
void points_text(char* buf, size_t n);

#endif
