#ifndef NODE_H
#define NODE_H

#include <stddef.h>
#include <time.h>

#include "config/config.h"
#include "route/route.h"

typedef struct {
    Config cfg;
    Hazards hz;
    Guidance now;
} Node;

extern Node node;

enum {
    PHASE_BOOT = 1,
    PHASE_SELFTEST,
    PHASE_STANDBY,
    PHASE_ACTIVE,
    PHASE_TEST,
    PHASE_SHUTDOWN
};

enum {
    END_STOPPED = 0,
    END_CONFIG = 3,
    END_HARDWARE = 4,
    END_NETWORK = 5,
    END_STORAGE = 6,
};

extern int use_timeout;

extern const char* db_path;

extern int node_phase;
extern time_t node_phase_since;
extern int run_id;

extern const char* STATE_NAME[4];
extern const char* STATE_KO[4];

void now_ms(char* buf, size_t n);
time_t mono_sec(void);

const char* phase_name(int phase);
const char* phase_ko(int phase);
void node_set_phase(int phase);
int node_untested(void);
int node_in_alert(void);
const char* node_mode(void);

void node_changed(const char* reason);

void guides_text(char* buf, size_t n);

#endif
