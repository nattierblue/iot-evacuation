#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "config/config.h"
#include "evacctl.h"

FILE* node_in;
int node_fd = -1;

int node_connect(int quiet) {
    node_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(cfg.policy.port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (node_fd < 0 || connect(node_fd, (struct sockaddr*)&addr, sizeof addr) < 0) {
        if (!quiet) {
            printf("노드(evacd)가 실행 중이 아닙니다 (포트 %d 에 응답 없음).\n", cfg.policy.port);
            printf("  켜기: sudo systemctl start evacd   (서비스 등록 전이면 다른 터미널에서 ./evacd)\n");
        }
        return -1;
    }
    node_in = fdopen(node_fd, "r");
    return node_in ? 0 : -1;
}

int node_ask(const char* line, char* answer, size_t n) {
    char out[160];
    snprintf(out, sizeof out, "%s\n", line);
    answer[0] = '\0';
    if (send(node_fd, out, strlen(out), 0) < 0 || !fgets(answer, (int)n, node_in)) {
        return -1;
    }
    answer[strcspn(answer, "\r\n")] = '\0';
    return 0;
}
