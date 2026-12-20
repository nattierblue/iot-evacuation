#include "app/command.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

#include "app/events.h"
#include "app/monitor.h"
#include "app/node.h"
#include "app/screen.h"
#include "app/server.h"
#include "app/status.h"
#include "app/testmode.h"
#include "config/config.h"
#include "store/store.h"

static int parse_edge(const char* args, Edge* e) {
    if (sscanf(args, "%d,%d,%d,%d", &e->x1, &e->y1, &e->x2, &e->y2) != 4) {
        return 0;
    }
    int dx = abs(e->x1 - e->x2), dy = abs(e->y1 - e->y2);
    if (dx + dy != 1) {
        return 0;
    }
    if (e->x1 < 0 || e->x1 >= node.cfg.layout.w || e->x2 < 0 || e->x2 >= node.cfg.layout.w ||
        e->y1 < 0 || e->y1 >= node.cfg.layout.h || e->y2 < 0 || e->y2 >= node.cfg.layout.h) {
        return 0;
    }
    return 1;
}

static int same_edge(Edge a, Edge b) {
    return (a.x1 == b.x1 && a.y1 == b.y1 && a.x2 == b.x2 && a.y2 == b.y2) ||
           (a.x1 == b.x2 && a.y1 == b.y2 && a.x2 == b.x1 && a.y2 == b.y1);
}

static int find_admin(Edge e) {
    for (int i = 0; i < node.hz.admin_n; i++) {
        if (same_edge(node.hz.admin[i], e)) {
            return i;
        }
    }
    return -1;
}

static int may_control(int fd) {
    char from[32];
    if (server_is_local(fd)) {
        return 1;
    }
    if (server_peer(fd, from, sizeof from) == 0) {
        for (int k = 0; k < node.cfg.policy.control_n; k++) {
            if (strcmp(from, node.cfg.policy.control[k]) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

static int is_control(const char* line) {
    return strcmp(line, "CLEAR") == 0 || strncmp(line, "BLOCK,", 6) == 0 || strncmp(line, "UNBLOCK,", 8) == 0 ||
           strncmp(line, "RESET,", 6) == 0;
}

static void admin_clear(int fd) {
    if (node.hz.admin_n > 0) {
        node.hz.admin_n = 0;
        store_save_admin(&node.hz);
        node_changed("관리자 차단 전체 해제");
    }
    server_reply(fd, "OK\n");
}

static void admin_block(int fd, char* line) {
    int block = (line[0] == 'B');
    Edge e;
    if (!parse_edge(strchr(line, ',') + 1, &e)) {
        server_reply(fd, "ERR 구간 형식\n");
        return;
    }
    if (!is_corridor(&node.cfg.layout, e.x1, e.y1) || !is_corridor(&node.cfg.layout, e.x2, e.y2)) {
        server_reply(fd, "ERR 복도가 아님\n");
        return;
    }
    int idx = find_admin(e);
    char reason[64];
    if (block && idx < 0) {
        if (node.hz.admin_n >= ADMIN_MAX) {
            server_reply(fd, "ERR 차단 개수 초과\n");
            return;
        }
        node.hz.admin[node.hz.admin_n++] = e;
        store_save_admin(&node.hz);
        snprintf(reason, sizeof reason, "관리자 차단 (%d,%d)-(%d,%d)", e.x1, e.y1, e.x2, e.y2);
        node_changed(reason);
    } else if (!block && idx >= 0) {
        node.hz.admin[idx] = node.hz.admin[--node.hz.admin_n];
        store_save_admin(&node.hz);
        snprintf(reason, sizeof reason, "관리자 해제 (%d,%d)-(%d,%d)", e.x1, e.y1, e.x2, e.y2);
        node_changed(reason);
    }
    server_reply(fd, "OK\n");
}

static void admin_reset(int fd, char* line) {
    int i = find_watch(&node.cfg.layout, line + 6);
    if (i < 0) {
        server_reply(fd, "ERR 그 ID의 관찰 지점 없음\n");
        return;
    }
    if (monitor_reset_fire(i)) {
        char reason[96];
        snprintf(reason, sizeof reason, "%s 화재 유지 해제(관리자)", who(i));
        node_changed(reason);
    }
    server_reply(fd, "OK\n");
}

static void note_stranger(const char* id) {
    static char strangers[8][NAME_LEN];
    static int stranger_n;
    for (int j = 0; j < stranger_n; j++) {
        if (strcmp(strangers[j], id) == 0) {
            return;
        }
    }
    if (stranger_n < 8) {
        char msg[128];
        snprintf(strangers[stranger_n++], NAME_LEN, "%s", id);
        snprintf(msg, sizeof msg, "설정에 없는 장치 ID %.15s 가 신호를 보냄 (무시함, site.c 확인)", id);
        event_record(msg);
    }
}

static void keep_value(int k, const char* value) {
    detector[k].value[0] = '\0';
    if (value) {
        snprintf(detector[k].value, sizeof detector[k].value, "%s", value);
        for (char* p = detector[k].value; *p; p++) {
            if (*p == '"' || *p == '\\') {
                *p = ' ';
            }
        }
    }
}

static void detector_report(char* line) {
    char* comma = strchr(line, ',');
    if (!comma) {
        printf("  (무시) 형식 오류: %s\n", line);
        return;
    }
    *comma = '\0';
    const char* id = line;
    char* state = comma + 1;
    char* value = strchr(state, ',');
    if (value) {
        *value++ = '\0';
    }
    if (camera_message(id, state)) {
        return;
    }
    if (testmode_active()) {
        testmode_heard(id, state, value);
        return;
    }
    int k = find_detector(id);
    if (k < 0) {
        note_stranger(id);
        return;
    }
    if (strcmp(state, "ERROR") == 0) {
        keep_value(k, value);
        detector[k].last_seen = mono_sec();
        detector_lost(k, "센서 이상");
        return;
    }
    int st = -1;
    for (int i = 0; i < 3; i++) {
        if (strcmp(state, STATE_NAME[i]) == 0) {
            st = i;
        }
    }
    if (st < 0) {
        printf("  (무시) 알 수 없는 상태: %s,%s\n", id, state);
        return;
    }
    keep_value(k, value);
    detector_message(k, st);
}

void command_line(int fd, char* line) {
    line[strcspn(line, "\r\n")] = '\0';
    if (line[0] == '\0') {
        return;
    }

    if (strcmp(line, "STATUS") == 0) {
        server_reply(fd, status_json());
        return;
    }
    if (strcmp(line, "HISTORY") == 0 || strncmp(line, "HISTORY,", 8) == 0) {
        int limit = 50;
        char filter[64] = "";
        if (line[7] == ',') {
            sscanf(line + 8, "%d,%63[^\n]", &limit, filter);
        }
        server_reply(fd, status_history(limit, filter[0] ? filter : NULL));
        return;
    }
    if (strncmp(line, "TEST,", 5) == 0) {
        testmode_command(fd, line + 5);
        return;
    }
    if (is_control(line)) {
        if (!may_control(fd)) {
            server_reply(fd, "ERR 이 주소는 조작 권한이 없음 (site.c 의 add_control 에 관제 노드 주소 등록)\n");
        } else if (testmode_active()) {
            server_reply(fd, "ERR 점검 모드에서는 쓸 수 없음\n");
        } else if (line[0] == 'C') {
            admin_clear(fd);
        } else if (line[0] == 'R') {
            admin_reset(fd, line);
        } else {
            admin_block(fd, line);
        }
        return;
    }
    detector_report(line);
}

void command_closed(int fd) {
    testmode_closed(fd);
}
