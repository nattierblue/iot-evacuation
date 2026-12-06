#include "app/testmode.h"

#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

#include "app/events.h"
#include "app/monitor.h"
#include "app/node.h"
#include "app/server.h"
#include "config/config.h"
#include "config/devices.h"
#include "drivers/lcd_sign.h"
#include "drivers/led.h"
#include "store/store.h"

#define MAX_HEARD (MAX_DET + 8)
typedef struct {
    char id[NAME_LEN];
    char state[12];
    char value[16];
    time_t at;
    int acts;
} Heard;

static Heard heard[MAX_HEARD];
static int heard_n;
static int owner = -1;
static time_t last_step;

int testmode_active(void) {
    return node_phase == PHASE_TEST;
}

static void begin(int fd) {
    owner = fd;
    heard_n = 0;
    last_step = mono_sec();
    node_set_phase(PHASE_TEST);
    led_only(-1);
    lcd_update(&node.hz, &node.now);
    for (int i = 0; i < node.cfg.devices.lcd_n; i++) {
        if (lcd_present(i)) {
            store_test_seen(&node.cfg, node.cfg.devices.lcds[i].id);
        }
    }
    event_record("점검 모드 시작: 유도등은 점검자가 직접 켠다, 감지 신호는 사건으로 치지 않는다");
}

static void end(const char* why) {
    int total, ok, bad;
    char msg[160];
    owner = -1;
    led_only(-1);
    store_test_count(&node.cfg, &total, &ok, &bad);
    snprintf(msg, sizeof msg, "점검 모드 종료(%s): 장치 %d개 중 확인 %d, 불량 %d, 미점검 %d", why, total, ok, bad,
             total - ok - bad);
    event_record(msg);
    monitor_init();
    monitor_restore();
    node_set_phase(PHASE_STANDBY);
    node_changed("대기: 감지 장치 확인 중");
}

void testmode_closed(int fd) {
    if (testmode_active() && fd == owner) {
        end("점검 연결 끊김");
    }
}

void testmode_tick(void) {
    if (testmode_active() && mono_sec() - last_step >= node.cfg.policy.test_idle) {
        end("점검 동작이 없어 자동 복귀");
    }
}

void testmode_heard(const char* id, const char* state, const char* value) {
    Heard* h = NULL;
    for (int k = 0; k < heard_n; k++) {
        if (strcmp(heard[k].id, id) == 0) {
            h = &heard[k];
        }
    }
    int known = (find_detector(id) >= 0);
    if (!h) {
        if (heard_n >= MAX_HEARD) {
            return;
        }
        h = &heard[heard_n++];
        memset(h, 0, sizeof *h);
        snprintf(h->id, sizeof h->id, "%s", id);
        strcpy(h->state, "NORMAL");
        if (known) {
            store_test_seen(&node.cfg, id);
        } else {
            char msg[96];
            snprintf(msg, sizeof msg, "점검: 설정에 없는 장치 ID %s 가 신호를 보냄", id);
            event_record(msg);
        }
    }
    int was_normal = (strcmp(h->state, "NORMAL") == 0);
    int is_normal = (strcmp(state, "NORMAL") == 0);
    if (was_normal && !is_normal) {
        h->acts++;
    }
    if (strcmp(h->state, state) != 0 && known) {
        char msg[128];
        snprintf(msg, sizeof msg, "점검: %s %s 수신%s%s", id, state, value && value[0] ? " " : "", value ? value : "");
        event_record(msg);
    }
    snprintf(h->state, sizeof h->state, "%s", state);
    snprintf(h->value, sizeof h->value, "%s", value ? value : "");
    h->at = mono_sec();
}

static void send_seen(int fd) {
    char out[4096] = "";
    time_t now = mono_sec();
    size_t used = 0;
    for (int k = 0; k < node.cfg.devices.det_n; k++) {
        const Heard* h = NULL;
        for (int j = 0; j < heard_n; j++) {
            if (strcmp(heard[j].id, node.cfg.devices.dets[k].id) == 0) {
                h = &heard[j];
            }
        }
        int silent = !h || now - h->at >= node.cfg.policy.timeout;
        used += snprintf(out + used, sizeof out - used, "detector,%s,%s,%s,%ld,%d\n", node.cfg.devices.dets[k].id,
                         silent ? "SILENT" : h->state, h ? h->value : "", h ? (long)(now - h->at) : 0L, h ? h->acts : 0);
    }
    for (int i = 0; i < node.cfg.devices.lcd_n; i++) {
        used += snprintf(out + used, sizeof out - used, "lcd,%s,%s,0x%02X,0,0\n", node.cfg.devices.lcds[i].id,
                         lcd_present(i) ? "FOUND" : "MISSING", lcd_address(i));
    }
    for (int j = 0; j < heard_n && used < sizeof out - 128; j++) {
        if (find_detector(heard[j].id) < 0) {
            used += snprintf(out + used, sizeof out - used, "unknown,%s,%s,%s,%ld,%d\n", heard[j].id, heard[j].state,
                             heard[j].value, (long)(now - heard[j].at), heard[j].acts);
        }
    }
    snprintf(out + used, sizeof out - used, ".\n");
    server_reply(fd, out);
}

void testmode_command(int fd, char* args) {
    if (!server_is_local(fd)) {
        server_reply(fd, "ERR 점검은 장치 본체에서만 할 수 있음\n");
        return;
    }
    if (strcmp(args, "BEGIN") == 0) {
        if (testmode_active() && fd != owner) {
            server_reply(fd, "ERR 다른 연결이 이미 점검 중\n");
        } else if (node_phase != PHASE_STANDBY && node_phase != PHASE_ACTIVE && !testmode_active()) {
            server_reply(fd, "ERR 아직 시작 중\n");
        } else if (!testmode_active() && node_in_alert()) {
            server_reply(fd, "ERR 경보 중에는 점검 모드로 바꿀 수 없음 (화재·장애물이 해소된 뒤에)\n");
        } else {
            if (!testmode_active()) {
                begin(fd);
            }
            server_reply(fd, "OK\n");
        }
        return;
    }
    if (!testmode_active()) {
        server_reply(fd, "ERR 점검 모드가 아님\n");
        return;
    }
    if (fd != owner) {
        server_reply(fd, "ERR 다른 연결이 점검 중\n");
        return;
    }
    if (strcmp(args, "SEEN") == 0) {
        send_seen(fd);
        return;
    }
    last_step = mono_sec();
    if (strcmp(args, "END") == 0) {
        end("점검자 종료");
        server_reply(fd, "OK\n");
    } else if (strcmp(args, "LED,OFF") == 0) {
        led_only(-1);
        server_reply(fd, "OK\n");
    } else if (strncmp(args, "LED,", 4) == 0) {
        DeviceRef d = device_find(&node.cfg, args + 4);
        if (d.kind != DEV_LED) {
            server_reply(fd, "ERR 그 ID의 LED 없음\n");
        } else {
            led_only(d.index);
            server_reply(fd, "OK\n");
        }
    } else if (strncmp(args, "LCD,", 4) == 0) {
        DeviceRef d = device_find(&node.cfg, args + 4);
        if (d.kind != DEV_LCD) {
            server_reply(fd, "ERR 그 ID의 LCD 없음\n");
        } else if (!lcd_present(d.index)) {
            server_reply(fd, "ERR 응답 없음\n");
        } else {
            lcd_show_id(d.index);
            server_reply(fd, "OK\n");
        }
    } else if (strncmp(args, "MARK,", 5) == 0) {
        char id[NAME_LEN] = "", result[8] = "", note[64] = "", msg[200];
        sscanf(args + 5, "%15[^,],%7[^,],%63[^\n]", id, result, note);
        DeviceRef d = device_find(&node.cfg, id);
        int ok = (strcmp(result, "OK") == 0);
        if (d.kind == DEV_NONE || (!ok && strcmp(result, "FAIL") != 0)) {
            server_reply(fd, "ERR 형식: MARK,장치ID,OK|FAIL[,메모]\n");
            return;
        }
        store_test_result(&node.cfg, id, ok, note);
        snprintf(msg, sizeof msg, "점검: %s %s %s%s%s", device_kind_ko(d.kind), id, ok ? "확인" : "불량", note[0] ? " - " : "",
                 note);
        event_record(msg);
        server_reply(fd, "OK\n");
    } else {
        server_reply(fd, "ERR 알 수 없는 점검 명령\n");
    }
}
