#include "app/events.h"

#include <stdio.h>

#include "app/monitor.h"
#include "app/node.h"
#include "app/screen.h"
#include "store/store.h"

#define EVENT_N 20

static Event events[EVENT_N];
static int event_n = 0, event_head = 0;

int event_count(void) {
    return event_n;
}

const Event* event_at(int k) {
    return &events[(event_head - 1 - k + EVENT_N) % EVENT_N];
}

void event_record_at(const char* ts, const char* msg) {
    Event* e = &events[event_head];
    snprintf(e->t, sizeof e->t, "%s", ts);
    snprintf(e->msg, sizeof e->msg, "%s", msg);
    event_head = (event_head + 1) % EVENT_N;
    if (event_n < EVENT_N) {
        event_n++;
    }
    char p[256], g[256];
    points_text(p, sizeof p);
    guides_text(g, sizeof g);
    store_add_event(msg, p, g);
}

void event_record(const char* msg) {
    char ts[32];
    now_ms(ts, sizeof ts);
    event_record_at(ts, msg);
    screen_event(ts, msg);
}
