#include "app/status.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/events.h"
#include "app/monitor.h"
#include "app/node.h"
#include "config/config.h"
#include "store/store.h"

__attribute__((format(printf, 3, 4))) static void addf(char* buf, size_t n, const char* fmt, ...) {
    size_t used = strlen(buf);
    if (used >= n - 1) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + used, n - used, fmt, ap);
    va_end(ap);
}

static const char* js(const char* text) {
    static char out[6][256];
    static int turn;
    char* buf = out[turn = (turn + 1) % 6];
    size_t used = 0;
    for (const unsigned char* p = (const unsigned char*)text; *p && used < sizeof out[0] - 3; p++) {
        if (*p == '"' || *p == '\\') {
            buf[used++] = '\\';
            buf[used++] = (char)*p;
        } else if (*p >= 0x20) {
            buf[used++] = (char)*p;
        }
    }
    buf[used] = '\0';
    return buf;
}

static void build_status(char* buf, size_t n) {
    char ts[32];
    now_ms(ts, sizeof ts);
    time_t now = mono_sec();
    buf[0] = '\0';
    addf(buf, n, "{\"time\":\"%s\",\"phase\":\"%s\",\"mode\":\"%s\",\"run\":%d,\"cell_m\":%g,\"map\":[", ts,
         phase_name(node_phase), node_mode(), run_id, node.cfg.layout.cell_m);
    for (int y = 0; y < node.cfg.layout.h; y++) {
        addf(buf, n, "%s\"%s\"", y ? "," : "", node.cfg.layout.map[y]);
    }
    addf(buf, n, "],\"points\":[");
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        const Point* s = &node.cfg.layout.watches[i];
        addf(buf, n,
             "%s{\"id\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"state\":\"%s\",\"text\":\"%s\","
             "\"kept_fire\":%d,\"unstable\":%d,\"devices\":[",
             i ? "," : "", s->id, js(s->name), s->x, s->y, STATE_NAME[node.hz.state[i]], point_text(i),
             kept_fire(i), point_unstable(i));
        int count = 0;
        for (int k = 0; k < node.cfg.devices.det_n; k++) {
            if (detector[k].point != i) {
                continue;
            }
            const char* st = detector[k].lost ? (detector[k].latched ? "FIRE" : "UNKNOWN") : STATE_NAME[detector[k].state];
            addf(buf, n,
                 "%s{\"id\":\"%s\",\"desc\":\"%s\",\"state\":\"%s\",\"value\":\"%s\",\"lost\":%d,"
                 "\"cause\":\"%s\",\"unstable\":%d,\"age\":%ld,\"recovering\":%ld,\"need\":%d}",
                 count++ ? "," : "", node.cfg.devices.dets[k].id, js(node.cfg.devices.dets[k].desc), st, detector[k].value, detector[k].lost,
                 detector[k].cause ? detector[k].cause : "", detector[k].unstable, (long)(now - detector[k].last_seen),
                 (detector[k].lost && detector[k].waiting) ? (long)(now - detector[k].good_since) : -1L, recover_need(&detector[k]));
        }
        addf(buf, n, "],\"cameras\":[");
        count = 0;
        for (int k = 0; k < node.cfg.devices.cam_n; k++) {
            if (strcmp(node.cfg.devices.cams[k].point, s->id) == 0) {
                addf(buf, n, "%s{\"id\":\"%s\",\"desc\":\"%s\",\"url\":\"%s\"}", count++ ? "," : "", node.cfg.devices.cams[k].id,
                     js(node.cfg.devices.cams[k].desc), node.cfg.devices.cams[k].url);
            }
        }
        addf(buf, n, "]}");
    }
    addf(buf, n, "],\"guides\":[");
    for (int g = 0; g < node.cfg.layout.guide_n; g++) {
        const Point* p = &node.cfg.layout.guides[g].point;
        const GuideRoute* gd = &node.now.guide[g];
        int base_dir = node.cfg.layout.guides[g].base_dir;
        if (!node.cfg.layout.guides[g].installed) {
            addf(buf, n,
                 "%s{\"id\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"installed\":false,\"dir\":\"\",\"exit\":\"\",\"cost\":0,"
                 "\"seconds\":0,\"default\":\"%s\",\"changed\":0}",
                 g ? "," : "", p->id, js(p->name), p->x, p->y, DIR_NAME[base_dir]);
            continue;
        }
        if (gd->dir == NO_ROUTE) {
            addf(buf, n, "%s{\"id\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"installed\":true,\"dir\":\"none\",\"exit\":\"\",\"cost\":0,",
                 g ? "," : "", p->id, js(p->name), p->x, p->y);
        } else {
            addf(buf, n, "%s{\"id\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"installed\":true,\"dir\":\"%s\",\"exit\":\"%s\",\"cost\":%.1f,",
                 g ? "," : "", p->id, js(p->name), p->x, p->y, DIR_NAME[gd->dir],
                 js(node.cfg.layout.exits[gd->exit].point.name), gd->cost);
        }
        addf(buf, n, "\"seconds\":%.0f,\"default\":\"%s\",\"changed\":%d}", gd->dir == NO_ROUTE ? 0 : gd->cost * node.cfg.layout.cell_m,
             DIR_NAME[base_dir], gd->dir != base_dir);
    }
    addf(buf, n, "],\"exits\":[");
    for (int e = 0; e < node.cfg.layout.exit_n; e++) {
        const Point* p = &node.cfg.layout.exits[e].point;
        addf(buf, n, "%s{\"id\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d}", e ? "," : "", p->id, js(p->name), p->x, p->y);
    }
    addf(buf, n, "],\"admin\":[");
    for (int i = 0; i < node.hz.admin_n; i++) {
        addf(buf, n, "%s[%d,%d,%d,%d]", i ? "," : "", node.hz.admin[i].x1, node.hz.admin[i].y1, node.hz.admin[i].x2, node.hz.admin[i].y2);
    }
    int total, ok, bad;
    store_test_count(&node.cfg, &total, &ok, &bad);
    addf(buf, n, "],\"tests\":{\"total\":%d,\"ok\":%d,\"fail\":%d},\"events\":[", total, ok, bad);
    for (int k = 0; k < event_count(); k++) {
        const Event* e = event_at(k);
        addf(buf, n, "%s{\"t\":\"%s\",\"msg\":\"%s\"}", k ? "," : "", e->t, js(e->msg));
    }
    addf(buf, n, "]}\n");
}

static char history_buf[65536];

static void add_json_text(const char* text) {
    size_t used = strlen(history_buf);
    for (const unsigned char* p = (const unsigned char*)text; *p && used < sizeof history_buf - 8; p++) {
        if (*p == '"' || *p == '\\') {
            history_buf[used++] = '\\';
            history_buf[used++] = (char)*p;
        } else if (*p < 0x20) {
            history_buf[used++] = ' ';
        } else {
            history_buf[used++] = (char)*p;
        }
    }
    history_buf[used] = '\0';
}

static void history_row(const char* at, const char* msg, const char* points, const char* guide_dirs, void* arg) {
    int* count = arg;
    if (strlen(history_buf) > sizeof history_buf - 1200) {
        return;
    }
    addf(history_buf, sizeof history_buf, "%s{\"at\":\"%s\",\"msg\":\"", (*count)++ ? "," : "", at);
    add_json_text(msg);
    addf(history_buf, sizeof history_buf, "\",\"points\":\"");
    add_json_text(points);
    addf(history_buf, sizeof history_buf, "\",\"guides\":\"");
    add_json_text(guide_dirs);
    addf(history_buf, sizeof history_buf, "\"}");
}

const char* status_json(void) {
    static char out[8192];
    build_status(out, sizeof out);
    return out;
}

const char* status_history(int limit, const char* filter) {
    int count = 0;
    if (limit < 1 || limit > 200) {
        limit = 50;
    }
    strcpy(history_buf, "[");
    store_events(limit, filter, history_row, &count);
    addf(history_buf, sizeof history_buf, "]\n");
    return history_buf;
}
