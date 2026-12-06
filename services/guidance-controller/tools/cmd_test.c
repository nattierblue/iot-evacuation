#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "config/config.h"
#include "config/devices.h"
#include "evacctl.h"
#include "store/store.h"

typedef struct {
    char kind[10], id[NAME_LEN], state[12], value[16];
    long age;
    int acts;
} Seen;
static Seen seen[MAX_DET + MAX_LCD + 16];
static int seen_n;

static int read_seen(void) {
    char line[160];
    seen_n = 0;
    if (send(node_fd, "TEST,SEEN\n", 10, 0) < 0) {
        return -1;
    }
    while (fgets(line, sizeof line, node_in) && strcmp(line, ".\n") != 0) {
        if (strncmp(line, "ERR", 3) == 0) {
            return -1;
        }
        Seen* e = &seen[seen_n];
        memset(e, 0, sizeof *e);
        char *f[6] = {0}, *p = line;
        line[strcspn(line, "\r\n")] = '\0';
        for (int k = 0; k < 6 && p; k++) {
            f[k] = p;
            p = strchr(p, ',');
            if (p) {
                *p++ = '\0';
            }
        }
        if (!f[5] || seen_n >= (int)(sizeof seen / sizeof seen[0])) {
            continue;
        }
        snprintf(e->kind, sizeof e->kind, "%s", f[0]);
        snprintf(e->id, sizeof e->id, "%s", f[1]);
        snprintf(e->state, sizeof e->state, "%s", f[2]);
        snprintf(e->value, sizeof e->value, "%s", f[3]);
        e->age = atol(f[4]);
        e->acts = atoi(f[5]);
        seen_n++;
    }
    return 0;
}

static const Seen* seen_of(const char* id) {
    for (int k = 0; k < seen_n; k++) {
        if (strcmp(seen[k].id, id) == 0) {
            return &seen[k];
        }
    }
    return NULL;
}

static const char* pad(const char* text, int width) {
    static char out[4][160];
    static int turn;
    char* buf = out[turn = (turn + 1) % 4];
    int cols = 0;
    for (const unsigned char* p = (const unsigned char*)text; *p; p++) {
        if ((*p & 0xC0) != 0x80) {
            cols += (*p >= 0xE0) ? 2 : 1;
        }
    }
    snprintf(buf, sizeof out[0], "%s%*s", text, cols < width ? width - cols : 0, "");
    return buf;
}

static const char* state_ko(const char* state) {
    return strcmp(state, "NORMAL") == 0 ? "정상" : strcmp(state, "OBSTACLE") == 0 ? "장애물"
                                               : strcmp(state, "FIRE") == 0       ? "화재"
                                               : strcmp(state, "ERROR") == 0      ? "센서 이상"
                                                                                  : state;
}

static int read_answer(char* buf, size_t n) {
    fflush(stdout);
    if (!fgets(buf, (int)n, stdin)) {
        buf[0] = '\0';
        return 0;
    }
    buf[strcspn(buf, "\r\n")] = '\0';
    return 1;
}

static int mark(const char* id, int ok, const char* note) {
    char line[160], answer[96];
    snprintf(line, sizeof line, "TEST,MARK,%s,%s%s%s", id, ok ? "OK" : "FAIL", note[0] ? "," : "", note);
    return (node_ask(line, answer, sizeof answer) == 0 && strcmp(answer, "OK") == 0) ? 0 : -1;
}

static int confirm(const char* id, const char* question) {
    char answer[96], note[64] = "";
    for (;;) {
        printf("  %-6s %s  [y 예 / n 아니오 / s 건너뜀] ", id, question);
        if (!read_answer(answer, sizeof answer)) {
            printf("\n");
            return 0;
        }
        if (answer[0] == 'y' || answer[0] == 'Y') {
            return mark(id, 1, "") == 0;
        }
        if (answer[0] == 's' || answer[0] == 'S') {
            return 1;
        }
        if (answer[0] == 'n' || answer[0] == 'N') {
            printf("         무엇이 보였는지 적어 두세요 (없으면 Enter): ");
            read_answer(note, sizeof note);
            for (char* p = note; *p; p++) {
                if (*p == ',') {
                    *p = ' ';
                }
            }
            return mark(id, 0, note) == 0;
        }
    }
}

static int step_scan(void) {
    char where[80];
    printf("\n[1/3] 장치 대조: 설정에 있는 장치가 실제로 응답하는가\n");
    printf("  감지 장치의 신호를 %d초 동안 기다립니다...\n", cfg.policy.timeout + 1);
    fflush(stdout);
    sleep((unsigned)cfg.policy.timeout + 1);
    if (read_seen() != 0) {
        return 0;
    }
    int missing = 0, extra = 0;
    for (int n = 0; n < device_count(&cfg); n++) {
        DeviceRef d = device_at(&cfg, n);
        if (d.kind == DEV_LED || d.kind == DEV_CAMERA) {
            continue;
        }
        const Seen* e = seen_of(d.id);
        device_where(&cfg, d, where, sizeof where);
        printf("  %s %-6s %s ", pad(device_kind_ko(d.kind), 9), d.id, pad(where, 24));
        if (!e || strcmp(e->state, "SILENT") == 0 || strcmp(e->state, "MISSING") == 0) {
            printf("응답 없음   ← %s\n", d.kind == DEV_LCD ? "전원·SDA/SCL 선, 버스와 주소(i2cdetect) 확인" : "센서 노드가 켜져 있는지, 보내는 장치 ID가 같은지 확인");
            missing++;
        } else if (d.kind == DEV_LCD) {
            printf("응답 (%s)\n", e->value);
        } else {
            printf("응답 (%s%s%s)\n", state_ko(e->state), e->value[0] ? " " : "", e->value);
        }
    }
    printf("  %s %s 응답을 알 수 없는 장치: 다음 단계에서 눈으로 확인\n", pad("LED", 9), pad("(전체)", 31));
    for (int k = 0; k < seen_n; k++) {
        if (strcmp(seen[k].kind, "unknown") == 0) {
            printf("  설정에 없는 장치 %s 가 신호를 보냄   ← site.c 에 등록이 빠졌거나 ID가 틀림\n", seen[k].id);
            extra++;
        }
    }
    if (missing || extra) {
        printf("  → 응답 없음 %d, 설정에 없음 %d. 고친 뒤 sudo ./evacctl test scan 으로 다시 확인\n", missing, extra);
    } else {
        printf("  → 설정과 일치\n");
    }
    return 1;
}

static int test_led(int k) {
    char line[64], answer[96], where[80], question[160];
    DeviceRef d = {cfg.devices.leds[k].id, DEV_LED, k};
    snprintf(line, sizeof line, "TEST,LED,%s", cfg.devices.leds[k].id);
    if (node_ask(line, answer, sizeof answer) != 0 || strcmp(answer, "OK") != 0) {
        return 0;
    }
    device_where(&cfg, d, where, sizeof where);
    if (cfg.devices.leds[k].kind == LED_RED) {
        snprintf(question, sizeof question, "%s 의 빨간 LED(경로 없음) 하나만 켜졌습니까?", where);
    } else {
        snprintf(question, sizeof question, "%s 의 %s 화살표 하나만 켜졌습니까?", where, ARROW[cfg.devices.leds[k].kind]);
    }
    return confirm(cfg.devices.leds[k].id, question);
}

static int test_lcd(int k) {
    char line[64], answer[96], where[80], question[160];
    DeviceRef d = {cfg.devices.lcds[k].id, DEV_LCD, k};
    device_where(&cfg, d, where, sizeof where);
    snprintf(line, sizeof line, "TEST,LCD,%s", cfg.devices.lcds[k].id);
    if (node_ask(line, answer, sizeof answer) != 0) {
        return 0;
    }
    if (strcmp(answer, "OK") != 0) {
        if (strstr(answer, "점검 모드")) {
            return 0;
        }
        printf("  %-6s %s: 응답 없음 → 불량으로 기록\n", cfg.devices.lcds[k].id, where);
        return mark(cfg.devices.lcds[k].id, 0, "응답 없음") == 0;
    }
    snprintf(question, sizeof question, "%s 의 LCD에 \"%s %s\" 와 화살표 4개가 보입니까?", where, cfg.devices.lcds[k].id, cfg.devices.lcds[k].guide);
    return confirm(cfg.devices.lcds[k].id, question);
}

static const Seen* wait_activation(int* over) {
    int before[sizeof seen / sizeof seen[0]];
    char ids[sizeof seen / sizeof seen[0]][NAME_LEN];
    *over = 0;
    if (read_seen() != 0) {
        *over = 1;
        return NULL;
    }
    int n0 = seen_n;
    for (int k = 0; k < n0; k++) {
        before[k] = seen[k].acts;
        strcpy(ids[k], seen[k].id);
    }
    for (;;) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(0, &fds);
        struct timeval tv = {0, 500000};
        if (select(1, &fds, NULL, NULL, &tv) > 0) {
            char skip[16];
            if (!read_answer(skip, sizeof skip)) {
                *over = 1;
            }
            return NULL;
        }
        if (read_seen() != 0) {
            *over = 1;
            return NULL;
        }
        for (int k = 0; k < seen_n; k++) {
            int old = 0;
            for (int j = 0; j < n0; j++) {
                if (strcmp(ids[j], seen[k].id) == 0) {
                    old = before[j];
                }
            }
            if (seen[k].acts > old) {
                return &seen[k];
            }
        }
    }
}

static int test_detector(int k) {
    char where[80];
    int over;
    DeviceRef d = {cfg.devices.dets[k].id, DEV_DETECTOR, k};
    device_where(&cfg, d, where, sizeof where);
    printf("  %-6s %s 의 %s 를 작동시키세요 (Enter = 건너뜀) ... ", cfg.devices.dets[k].id, where, cfg.devices.dets[k].desc);
    fflush(stdout);
    for (;;) {
        const Seen* e = wait_activation(&over);
        if (over) {
            printf("\n");
            return 0;
        }
        if (!e) {
            printf("건너뜀\n");
            return 1;
        }
        if (strcmp(e->state, "ERROR") == 0) {
            printf("\n         (%s 센서 이상 신호. 다시 작동시키세요) ... ", e->id);
            fflush(stdout);
            continue;
        }
        if (strcmp(e->id, cfg.devices.dets[k].id) == 0) {
            printf("\n         → %s %s 수신%s%s: 확인\n", e->id, state_ko(e->state), e->value[0] ? " " : "", e->value);
            return mark(cfg.devices.dets[k].id, 1, "") == 0;
        }
        printf("\n         (%s 가 반응함. %s 를 계속 기다림, Enter = 건너뜀) ... ", e->id, cfg.devices.dets[k].id);
        fflush(stdout);
    }
}

static int test_camera(int k) {
    char where[80], question[200];
    DeviceRef d = {cfg.devices.cams[k].id, DEV_CAMERA, k};
    device_where(&cfg, d, where, sizeof where);
    snprintf(question, sizeof question, "관제 화면의 %s 칸에 %s 가 실제로 보입니까? (그 앞에서 손을 흔들어 본다)", cfg.devices.cams[k].id, where);
    return confirm(cfg.devices.cams[k].id, question);
}

static int step_outputs(void) {
    char answer[96];
    printf("\n[2/3] 출력 점검: LED와 LCD를 하나씩 켠다. 설정에 적힌 그 자리의 그것이 켜지는지 본다. 카메라는 화면으로 확인한다\n");
    for (int k = 0; k < cfg.devices.led_n; k++) {
        if (!test_led(k)) {
            return 0;
        }
    }
    node_ask("TEST,LED,OFF", answer, sizeof answer);
    for (int k = 0; k < cfg.devices.lcd_n; k++) {
        if (!test_lcd(k)) {
            return 0;
        }
    }
    for (int k = 0; k < cfg.devices.cam_n; k++) {
        if (!test_camera(k)) {
            return 0;
        }
    }
    return 1;
}

static int step_inputs(void) {
    printf("\n[3/3] 입력 점검: 감지 장치를 하나씩 실제로 작동시킨다. 그 장치의 ID로 들어오는지 본다\n");
    for (int k = 0; k < cfg.devices.det_n; k++) {
        if (!test_detector(k)) {
            return 0;
        }
    }
    return 1;
}

static int test_report(void) {
    int total, ok, bad;
    char where[80];
    printf("\n점검 기록 (site.c 의 장치)\n");
    for (int n = 0; n < device_count(&cfg); n++) {
        DeviceRef d = device_at(&cfg, n);
        TestRecord c;
        store_test_get(&cfg, d.id, &c);
        device_where(&cfg, d, where, sizeof where);
        const char* result = strcmp(c.result, "ok") == 0 ? "확인" : strcmp(c.result, "fail") == 0 ? "불량"
                                                                                                  : "미점검";
        printf("  %s %-6s %s %s %-16.16s  %s\n", pad(device_kind_ko(d.kind), 9), d.id, pad(where, 24), pad(result, 6), c.tested_at,
               c.note);
    }
    store_test_count(&cfg, &total, &ok, &bad);
    printf("  → 장치 %d개 중 확인 %d, 불량 %d, 미점검 %d\n", total, ok, bad, total - ok - bad);
    if (ok < total) {
        printf("  남은 장치는 고친 뒤 하나씩: sudo ./evacctl test 장치ID\n");
    }
    return total - ok;
}

int site_test(const char* what) {
    char answer[96];
    if (load_site() != 0) {
        return 1;
    }
    if (strcmp(what, "report") == 0) {
        return test_report() ? 1 : 0;
    }
    DeviceRef one = device_find(&cfg, what);
    int all = (strcmp(what, "all") == 0);
    if (!all && one.kind == DEV_NONE && strcmp(what, "scan") != 0 && strcmp(what, "outputs") != 0 &&
        strcmp(what, "inputs") != 0) {
        printf("%s: 그런 장치 ID가 없습니다. 점검 대상: scan, outputs, inputs, report, 또는 장치 ID\n", what);
        return 1;
    }
    if (need_admin() || node_connect(0) != 0) {
        return 1;
    }
    if (node_ask("TEST,BEGIN", answer, sizeof answer) != 0 || strcmp(answer, "OK") != 0) {
        printf("점검 모드로 바꿀 수 없습니다: %s\n", answer);
        return 1;
    }
    printf("노드를 점검 모드로 바꿨습니다.\n");
    printf("  지금부터 유도등은 안내를 하지 않고, 감지 신호는 사건으로 기록되지 않습니다.\n");
    printf("  끝나거나 중단되면, 또는 %d초 동안 점검 동작이 없으면 노드는 스스로 운영으로 돌아갑니다.\n", cfg.policy.test_idle);

    int done = 1;
    if (one.kind == DEV_LED) {
        done = test_led(one.index);
    } else if (one.kind == DEV_LCD) {
        done = test_lcd(one.index);
    } else if (one.kind == DEV_DETECTOR) {
        done = test_detector(one.index);
    } else if (one.kind == DEV_CAMERA) {
        done = test_camera(one.index);
    } else {
        done = (all || strcmp(what, "scan") == 0) ? step_scan() : 1;
        done = done && ((all || strcmp(what, "outputs") == 0) ? step_outputs() : 1);
        done = done && ((all || strcmp(what, "inputs") == 0) ? step_inputs() : 1);
    }
    if (node_ask("TEST,END", answer, sizeof answer) != 0 || strcmp(answer, "OK") != 0) {
        printf("\n점검 모드가 이미 끝나 있었습니다 (%d초 동안 점검 동작이 없었거나 노드가 멈춤). 여기까지의 결과는 저장되어 있습니다.\n",
               cfg.policy.test_idle);
    } else if (!done) {
        printf("\n점검을 중단했습니다. 여기까지의 결과는 저장되어 있습니다.\n");
    }
    fclose(node_in);
    int left = test_report();
    printf("\n노드는 감지 장치를 다시 확인한 뒤 운영으로 돌아갑니다\n");
    return left ? 1 : 0;
}
