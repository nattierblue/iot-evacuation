#include "app/monitor.h"

#include <stdio.h>
#include <string.h>

#include "app/node.h"
#include "store/store.h"

static void update_point(int i);

DevInfo detector[MAX_DET];
static int fire_saved[MAX_WATCH];

/* 카메라 판별 (지점별): 마지막으로 받은 "사람 있음/없음"과 받은 시각. 받은 적 없으면 cam_seen = 0 */
#define CAM_ALIVE 10 /* 이 시간(초) 동안 카메라 소식이 없으면 카메라 없이 초음파만으로 판단 */
#define CAM_AFTER 2  /* 막힌 뒤 이만큼 지나서 온 판별만 쓴다 (그 전 것은 막히기 전 사진일 수 있음) */
static int cam_person[MAX_WATCH];
static time_t cam_seen[MAX_WATCH];
static time_t blocked_since[MAX_WATCH]; /* 초음파가 막힘으로 읽기 시작한 시각. 0 = 안 막힘 */

void monitor_init(void) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        memset(&detector[k], 0, sizeof detector[k]);
        detector[k].point = find_watch(&node.cfg.layout, node.cfg.devices.dets[k].point);
        detector[k].last_seen = mono_sec();
        detector[k].lost = use_timeout;
        detector[k].cause = use_timeout ? "시작 전" : NULL;
    }
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        update_point(i);
    }
}

int monitor_restore(void) {
    int kept = 0;
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        fire_saved[i] = store_get_fire(node.cfg.layout.watches[i].id);
        if (fire_saved[i]) {
            for (int k = 0; k < node.cfg.devices.det_n; k++) {
                if (detector[k].point == i) {
                    detector[k].latched = 1;
                    detector[k].lost = 1;
                    detector[k].cause = "재시작 전 화재";
                }
            }
            kept++;
        }
        update_point(i);
    }
    return kept;
}

const char* who(int i) {
    static char text[NAME_LEN + TITLE_LEN + 4];
    const Point* pt = &node.cfg.layout.watches[i];
    if (strcmp(pt->id, pt->name) == 0) {
        return pt->id;
    }
    snprintf(text, sizeof text, "%s(%s)", pt->id, pt->name);
    return text;
}

int find_detector(const char* id) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (strcmp(node.cfg.devices.dets[k].id, id) == 0) {
            return k;
        }
    }
    return -1;
}

int kept_fire(int i) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].point == i && detector[k].latched) {
            return 1;
        }
    }
    return 0;
}

int point_unstable(int i) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].point == i && detector[k].unstable) {
            return 1;
        }
    }
    return 0;
}

/* 초음파가 막혔다고 할 때, 카메라 판별까지 보고 장애물인지 정한다
   - 카메라 소식이 없으면: 초음파만 믿고 장애물
   - 막힌 뒤의 판별이 아직 없으면: 기다린다 (장애물 아님)
   - 사람이 보이면: 지나가는 중이므로 장애물 아님 / 안 보이면: 장애물 */
static int is_obstacle(int i) {
    time_t now = mono_sec();
    if (cam_seen[i] == 0 || now - cam_seen[i] > CAM_ALIVE) {
        return 1;
    }
    if (cam_seen[i] < blocked_since[i] + CAM_AFTER) {
        return 0;
    }
    return !cam_person[i];
}

static void update_point(int i) {
    int fire = 0, obstacle = 0, lost = 0;
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].point != i) {
            continue;
        }
        if (detector[k].latched) {
            fire = 1;
        } else if (detector[k].lost) {
            lost = 1;
        } else if (detector[k].state == FIRE) {
            fire = 1;
        } else if (detector[k].state == OBSTACLE) {
            obstacle = 1;
        }
    }
    if (!obstacle) {
        blocked_since[i] = 0;
    } else {
        if (blocked_since[i] == 0) {
            blocked_since[i] = mono_sec();
        }
        obstacle = is_obstacle(i);
    }
    node.hz.state[i] = fire ? FIRE : obstacle ? OBSTACLE
                                 : lost       ? UNKNOWN
                                              : NORMAL;
}

const char* point_text(int i) {
    if (kept_fire(i)) {
        return "화재(유지)";
    }
    return STATE_KO[node.hz.state[i]];
}

int monitor_all_confirmed(void) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].lost && detector[k].cause && strcmp(detector[k].cause, "시작 전") == 0) {
            return 0;
        }
    }
    return 1;
}

int monitor_any_lost(void) {
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].lost) {
            return 1;
        }
    }
    return 0;
}

void points_text(char* buf, size_t n) {
    buf[0] = '\0';
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        char one[64];
        snprintf(one, sizeof one, "%s%s=%s", i ? " " : "", node.cfg.layout.watches[i].id, point_text(i));
        strncat(buf, one, n - strlen(buf) - 1);
        for (int k = 0; k < node.cfg.devices.det_n; k++) {
            if (detector[k].point == i && detector[k].value[0]) {
                snprintf(one, sizeof one, "[%s %s]", node.cfg.devices.dets[k].id, detector[k].value);
                strncat(buf, one, n - strlen(buf) - 1);
            }
        }
    }
}

void monitor_save_fires(void) {
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        int fire = (node.hz.state[i] == FIRE);
        if (fire != fire_saved[i]) {
            store_set_fire(node.cfg.layout.watches[i].id, fire);
            fire_saved[i] = fire;
        }
    }
}

int monitor_reset_fire(int i) {
    if (!kept_fire(i)) {
        return 0;
    }
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (detector[k].point == i) {
            detector[k].latched = 0;
            detector[k].state = NORMAL;
        }
    }
    update_point(i);
    return 1;
}

static int sensor_fault(const DevInfo* d) {
    return d->cause && strcmp(d->cause, "센서 이상") == 0;
}

int recover_need(const DevInfo* d) {
    if (sensor_fault(d)) {
        return 0;
    }
    return d->unstable ? node.cfg.policy.stable : node.cfg.policy.recover;
}

static int count_drop(DevInfo* d, time_t now) {
    d->drops[d->drop_i] = now;
    d->drop_i = (d->drop_i + 1) % node.cfg.policy.drop_count;
    int recent = 0;
    for (int j = 0; j < node.cfg.policy.drop_count; j++) {
        if (d->drops[j] && now - d->drops[j] <= node.cfg.policy.drop_window) {
            recent++;
        }
    }
    if (recent < node.cfg.policy.drop_count || d->unstable) {
        return 0;
    }
    d->unstable = 1;
    return 1;
}

void detector_lost(int k, const char* cause) {
    DevInfo* d = &detector[k];
    time_t now = mono_sec();
    int fault = strcmp(cause, "센서 이상") == 0;
    d->waiting = 0;
    if (d->lost) {
        if (!fault && sensor_fault(d)) {
            d->cause = cause;
        }
        return;
    }
    d->lost = 1;
    d->cause = cause;

    int became_unstable = fault ? 0 : count_drop(d, now);

    char reason[160];
    snprintf(reason, sizeof reason, "%s %s → %s", node.cfg.devices.dets[k].id, cause, who(d->point));
    if (d->state == FIRE) {
        d->latched = 1;
        strncat(reason, ", 화재 유지", sizeof reason - strlen(reason) - 1);
    }
    if (became_unstable) {
        strncat(reason, ", 통신 불안정", sizeof reason - strlen(reason) - 1);
    }
    update_point(d->point);
    node_changed(reason);
}

void detector_message(int k, int st) {
    DevInfo* d = &detector[k];
    time_t now = mono_sec();
    time_t gap = now - d->last_seen;
    d->last_seen = now;
    char reason[160];

    if (d->lost && use_timeout) {
        if (!d->waiting || gap > node.cfg.policy.gap) {
            d->waiting = 1;
            d->good_since = now;
        }
        int need = recover_need(d);
        if (now - d->good_since < need) {
            return;
        }
        int first = d->cause && strcmp(d->cause, "시작 전") == 0;
        if (need == 0) {
            snprintf(reason, sizeof reason, "%s 센서 복구 → %s", node.cfg.devices.dets[k].id, who(d->point));
        } else {
            snprintf(reason, sizeof reason, "%s 수신 %s(%d초 연속) → %s", node.cfg.devices.dets[k].id, first ? "확인" : "복구", need, who(d->point));
            d->unstable = 0;
        }
        d->lost = 0;
        d->waiting = 0;
        d->latched = 0;
        d->cause = NULL;
        d->state = st;
        update_point(d->point);
        node_changed(reason);
        return;
    }

    int was_lost = d->lost;
    d->lost = 0;
    if (d->state != st || was_lost) {
        d->state = st;
        snprintf(reason, sizeof reason, "%s %s → %s", node.cfg.devices.dets[k].id, STATE_KO[st], who(d->point));
        update_point(d->point);
        node_changed(reason);
    }
}

/* 지점 상태를 다시 정하고, 바뀌었으면 경로를 다시 계산한다 */
static void recheck_point(int i, const char* reason) {
    int before = node.hz.state[i];
    update_point(i);
    if (node.hz.state[i] != before) {
        node_changed(reason);
    }
}

/* 영상 노드가 보낸 한 줄 (예: CM-01,PERSON,1). 카메라 ID가 아니면 0 */
int camera_message(const char* id, const char* state) {
    for (int c = 0; c < node.cfg.devices.cam_n; c++) {
        if (strcmp(node.cfg.devices.cams[c].id, id) != 0) {
            continue;
        }
        int i = find_watch(&node.cfg.layout, node.cfg.devices.cams[c].point);
        if (i >= 0) {
            char reason[160];
            cam_person[i] = (strcmp(state, "PERSON") == 0);
            cam_seen[i] = mono_sec();
            snprintf(reason, sizeof reason, "%s 사람 %s → %s", id, cam_person[i] ? "있음" : "없음", who(i));
            recheck_point(i, reason);
        }
        return 1;
    }
    return 0;
}

void monitor_tick(void) {
    time_t now = mono_sec();
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        if (blocked_since[i]) {
            recheck_point(i, "카메라 소식 없음 → 초음파만으로 판단");
        }
    }
    if (!use_timeout) {
        return;
    }
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        if (now - detector[k].last_seen >= node.cfg.policy.timeout) {
            detector_lost(k, "수신 끊김");
        } else if (detector[k].waiting && now - detector[k].last_seen > node.cfg.policy.gap) {
            detector[k].waiting = 0;
        }
    }
}
