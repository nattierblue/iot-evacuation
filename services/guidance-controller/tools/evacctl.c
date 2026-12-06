#include "evacctl.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/config.h"
#include "store/store.h"

Config cfg;

static char** my_argv;
static int my_argc;

int need_admin(void) {
    if (geteuid() == 0) {
        return 0;
    }
    printf("이 명령은 노드의 동작을 바꾸므로 관리자 권한이 필요합니다. 이렇게 실행하세요:\n  sudo");
    for (int k = 0; k < my_argc; k++) {
        printf(strchr(my_argv[k], ' ') ? " \"%s\"" : " %s", my_argv[k]);
    }
    printf("\n");
    return 1;
}

int load_site(void) {
    return site_load(&cfg) != 0 ? 1 : 0;
}

static int usage(void) {
    printf(
        "evacctl - 장치를 하나씩 점검하는 도구 (★ = sudo 로 실행)\n"
        "  노드(./evacd)가 켜져 있어야 한다. 그동안 노드는 점검 모드가 되고, 끝나면 운영으로 돌아간다\n"
        "\n"
        "★ ./evacctl test                         전체: 장치 대조 → 출력(LED, LCD) → 입력(감지 장치)\n"
        "★ ./evacctl test scan|outputs|inputs     한 부분만\n"
        "★ ./evacctl test 장치ID                  그 장치 하나만 (선을 고친 뒤)\n"
        "  ./evacctl test report                  점검 기록 보기\n");
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        return usage();
    }
    signal(SIGPIPE, SIG_IGN);
    config_reset(&cfg);
    my_argc = argc;
    my_argv = argv;
    if (strcmp(argv[1], "test") != 0) {
        return usage();
    }

    if (store_open_read(DEFAULT_DB) != 0) {
        printf("기록이 없습니다: 이 장치에서 노드(./evacd)가 아직 돈 적이 없음\n");
        return 1;
    }
    int rc = site_test(argc >= 3 ? argv[2] : "all");
    store_close();
    return rc;
}
