#include "app/node.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/events.h"
#include "app/monitor.h"
#include "app/screen.h"
#include "config/config.h"
#include "drivers/lcd_sign.h"
#include "drivers/led.h"
#include "store/store.h"

const char* STATE_NAME[4] = {"NORMAL", "OBSTACLE", "FIRE", "UNKNOWN"};
const char* STATE_KO[4] = {"정상", "장애물", "화재", "확인 불가"};

int use_timeout = 1;
const char* db_path = DEFAULT_DB;

Node node;

int node_phase = PHASE_BOOT;
time_t node_phase_since;
int run_id = 0;

void now_ms(char* buf, size_t n) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tm;
    localtime_r(&ts.tv_sec, &tm);
    snprintf(buf, n, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec, (int)(ts.tv_nsec / 1000000));
}

time_t mono_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec;
}

const char* phase_name(int phase) {
    static const char* NAME[] = {"", "BOOT", "SELFTEST", "STANDBY", "ACTIVE", "TEST", "SHUTDOWN"};
    return (phase >= 1 && phase <= 6) ? NAME[phase] : "";
}

const char* phase_ko(int phase) {
    static const char* NAME[] = {"", "시작", "자가 점검", "대기", "운영", "점검 모드", "종료"};
    return (phase >= 1 && phase <= 6) ? NAME[phase] : "";
}

void node_set_phase(int phase) {
    node_phase = phase;
    node_phase_since = mono_sec();
    store_run_phase(run_id, phase_name(phase));
    lcd_set_banner(phase == PHASE_STANDBY ? "STARTING..." : phase == PHASE_TEST ? "TEST MODE"
                                                                                : NULL);
}

int node_untested(void) {
    int total, ok, bad;
    store_test_count(&node.cfg, &total, &ok, &bad);
    return total - ok;
}

int node_in_alert(void) {
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        if (node.hz.state[i] == FIRE || node.hz.state[i] == OBSTACLE) {
            return 1;
        }
    }
    return 0;
}

const char* node_mode(void) {
    if (node_in_alert()) {
        return "alert";
    }
    return monitor_any_lost() ? "degraded" : "normal";
}

void guides_text(char* buf, size_t n) {
    buf[0] = '\0';
    const Layout* l = &node.cfg.layout;
    for (int g = 0; g < l->guide_n; g++) {
        if (!l->guides[g].installed) {
            continue;
        }
        const GuideRoute* r = &node.now.guide[g];
        char one[48];
        const char* gap = buf[0] ? " " : "";
        if (r->dir == NO_ROUTE) {
            snprintf(one, sizeof one, "%s%s경로없음", gap, l->guides[g].point.id);
        } else {
            snprintf(one, sizeof one, "%s%s%s%s", gap, l->guides[g].point.id, ARROW[r->dir], l->exits[r->exit].point.name);
        }
        strncat(buf, one, n - strlen(buf) - 1);
    }
}

void node_changed(const char* reason) {
    char ts[32];
    now_ms(ts, sizeof ts);
    route_compute(&node.cfg.layout, &node.cfg.policy, &node.hz, &node.now);
    led_update(&node.now);
    lcd_update(&node.hz, &node.now);
    monitor_save_fires();
    event_record_at(ts, reason);
    screen_changed(ts, reason);
}
