#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "app/events.h"
#include "app/monitor.h"
#include "app/node.h"
#include "app/screen.h"
#include "app/server.h"
#include "app/testmode.h"
#include "config/config.h"
#include "drivers/lcd_sign.h"
#include "drivers/led.h"
#include "store/store.h"

static volatile sig_atomic_t stop_requested = 0;
static int hardware_ready = 0;

static void on_signal(int sig) {
    (void)sig;
    stop_requested = 1;
}

static void read_options(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-d") == 0 && i + 1 < argc) {
            db_path = argv[++i];
        } else if (strcmp(argv[i], "-n") == 0) {
            use_timeout = 0;
        }
    }
}

static int load_settings(void) {
    if (site_load(&node.cfg) != 0) {
        printf("건물 정보(site.c)에 오류가 있어 시작하지 않습니다\n");
        return -1;
    }
    return 0;
}

static int boot(void) {
    char summary[128], prev[32], msg[256];

    if (load_settings() != 0) {
        return END_CONFIG;
    }
    if (store_open(db_path) != 0) {
        return END_STORAGE;
    }

    if (server_open(node.cfg.policy.port) != 0) {
        printf("포트 %d 를 열 수 없습니다. 이미 실행 중인지 확인하세요: pgrep -a evacd\n", node.cfg.policy.port);
        return END_NETWORK;
    }

    run_id = store_run_begin(prev, sizeof prev);

    if (led_init(&node.cfg) == -1) {
        printf("GPIO를 쓸 수 없습니다 (wiringPi 시작 실패)\n");
        return END_HARDWARE;
    }
    hardware_ready = 1;
    node_set_phase(PHASE_BOOT);

    node.hz.admin_n = 0;
    monitor_init();
    store_load_admin(&node.hz, &node.cfg.layout);
    int kept = monitor_restore();

    route_compute(&node.cfg.layout, &node.cfg.policy, &node.hz, &node.now);
    config_summary(&node.cfg, summary, sizeof summary);
    snprintf(msg, sizeof msg, "시작 (%s)", summary);
    if (prev[0]) {
        snprintf(msg + strlen(msg), sizeof msg - strlen(msg), ", 이전 실행(%s 시작)은 비정상 종료", prev);
    }
    int left = node_untested();
    if (left > 0) {
        snprintf(msg + strlen(msg), sizeof msg - strlen(msg), ", 점검 안 된 장치 %d개", left);
    }
    if (node.hz.admin_n || kept) {
        snprintf(msg + strlen(msg), sizeof msg - strlen(msg), ", 복원: 관리자 차단 %d곳, 화재 유지 %d곳", node.hz.admin_n, kept);
    }
    event_record(msg);
    return -1;
}

static void self_test(void) {
    char msg[96];
    node_set_phase(PHASE_SELFTEST);
    led_lamp_test();
    lcd_init(&node.cfg);
    snprintf(msg, sizeof msg, "자가 점검: LED %d개 점등, LCD %d/%d대 응답", led_count(), lcd_found(), node.cfg.devices.lcd_n);
    event_record(msg);
}

static int serve(void) {
    node_set_phase(PHASE_STANDBY);
    node_changed("대기: 감지 장치 확인 중");

    while (!stop_requested) {
        if (server_poll() != 0) {
            return END_NETWORK;
        }
        if (testmode_active()) {
            testmode_tick();
            continue;
        }
        monitor_tick();

        if (node_phase == PHASE_STANDBY) {
            int all = monitor_all_confirmed();
            if (all || mono_sec() - node_phase_since >= node.cfg.policy.stable) {
                char why[160];
                int left = node_untested();
                node_set_phase(PHASE_ACTIVE);
                if (left > 0) {
                    snprintf(why, sizeof why, "시운전 시작: 현장 점검이 안 된 장치 %d개 (sudo ./evacctl test)%s", left,
                             all ? "" : ", 일부 감지 장치 미확인");
                } else {
                    snprintf(why, sizeof why, "운영 시작%s", all ? "" : " (일부 감지 장치 미확인)");
                }
                node_changed(why);
            }
        }
    }
    return END_STOPPED;
}

static const char* end_text(int why) {
    switch (why) {
        case END_STOPPED:
            return "정지 요청";
        case END_CONFIG:
            return "건물 정보 오류";
        case END_HARDWARE:
            return "GPIO 사용 불가";
        case END_NETWORK:
            return "통신 오류";
        case END_STORAGE:
            return "저장소 오류";
    }
    return "알 수 없음";
}

static int shutdown_node(int why) {
    char msg[96];
    int was_serving = (run_id > 0);
    if (run_id > 0) {
        node_set_phase(PHASE_SHUTDOWN);
    }
    if (hardware_ready) {
        for (int g = 0; g < node.cfg.layout.guide_n; g++) {
            node.now.guide[g].dir = node.cfg.layout.guides[g].base_dir;
            node.now.guide[g].exit = node.cfg.layout.guides[g].exit;
        }
        led_update(&node.now);
        lcd_show_offline(&node.hz, &node.now);
    }
    if (run_id > 0) {
        snprintf(msg, sizeof msg, "종료: %s%s", end_text(why),
                 was_serving && hardware_ready ? ", 기본 방향 표시" : "");
        event_record(msg);
        store_run_end(run_id, end_text(why));
    }
    server_close();
    store_close();
    printf("\n종료: %s\n", end_text(why));
    fflush(stdout);
    return why;
}

int main(int argc, char** argv) {
    read_options(argc, argv);

    struct sigaction sa = {0};
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int why = boot();
    if (why == -1) {
        self_test();
        why = serve();
    }
    shutdown_node(why);
    return why;
}
