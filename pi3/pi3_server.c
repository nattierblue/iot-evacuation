/*
 * pi3_server.c - Receives point states from Pi 1 and recalculates routes (Pi 3).
 *
 * Protocol: one message per line, "POINT,STATE\n" (e.g. "X,OBSTACLE").
 * If a point sends nothing for TIMEOUT_SEC seconds, it is set to UNKNOWN (blocked).
 *
 * Build: gcc pi3_server.c route.c -o pi3_server
 * Run:   ./pi3_server       normal mode
 *        ./pi3_server -n    manual test mode (no timeout, starts as NORMAL)
 */
#define _POSIX_C_SOURCE 200809L
#include "route.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>

#define PORT 5000
#define TIMEOUT_SEC 5

const char *STATE_NAME[4] = {"NORMAL", "OBSTACLE", "FIRE", "UNKNOWN"};
int use_timeout = 1;

void now_str(char *buf, size_t n) {
    time_t t = time(NULL);
    strftime(buf, n, "%H:%M:%S", localtime(&t));
}

/* Recalculate and print the result */
void on_state_changed(const char *reason) {
    char ts[16]; now_str(ts, sizeof ts);
    compute_routes();
    printf("\n[%s] %s  → ", ts, reason);
    for (int i = 0; i < OBS_N; i++)
        printf("%s %s=%s", i ? "," : "", sensors[i].where.name, STATE_NAME[sensors[i].state]);
    printf("\n");
    print_guides();
    fflush(stdout);
}

/* Parse one line; invalid lines are ignored */
void handle_line(char *line) {
    line[strcspn(line, "\r\n")] = '\0';
    if (line[0] == '\0') return;

    char *comma = strchr(line, ',');
    if (!comma) { printf("  (무시) 형식 오류: %s\n", line); return; }
    *comma = '\0';
    const char *point = line, *state = comma + 1;

    int idx = find_sensor(point);

    int st = -1;
    for (int i = 0; i < 4; i++) if (strcmp(state, STATE_NAME[i]) == 0) st = i;

    if (idx < 0 || st < 0) { printf("  (무시) 알 수 없는 지점/상태: %s,%s\n", point, state); return; }

    Sensor *s = &sensors[idx];
    s->last_seen = time(NULL);
    if (s->state != st) {
        s->state = st;
        char reason[64];
        snprintf(reason, sizeof reason, "%s 상태 수신", point);
        on_state_changed(reason);
    }
}

/* Mark points that have been silent too long as UNKNOWN */
void check_timeouts(void) {
    if (!use_timeout) return;
    time_t now = time(NULL);
    for (int i = 0; i < OBS_N; i++) {
        Sensor *s = &sensors[i];
        if (s->state != UNKNOWN && now - s->last_seen >= TIMEOUT_SEC) {
            s->state = UNKNOWN;
            char reason[64];
            snprintf(reason, sizeof reason, "%s 수신 끊김(%d초)", s->where.name, TIMEOUT_SEC);
            on_state_changed(reason);
        }
    }
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "-n") == 0) use_timeout = 0;

    /* Nothing received yet, so start as UNKNOWN (NORMAL in manual mode) */
    set_all_sensor_states(use_timeout ? UNKNOWN : NORMAL);
    admin_n = 0;
    for (int i = 0; i < OBS_N; i++) sensors[i].last_seen = time(NULL);
    on_state_changed("시작");

    /* TCP server: socket -> bind -> listen */
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) { perror("socket"); return 1; }
    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);   /* allow quick restart on the same port */
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    if (bind(server, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    if (listen(server, 1) < 0) { perror("listen"); return 1; }
    printf("포트 %d에서 Pi 1 접속 대기 중%s\n", PORT, use_timeout ? "" : " (수동 모드)");
    fflush(stdout);

    int client = -1;
    char buf[512]; size_t len = 0;

    while (1) {
        /* Wake up at least once a second to check connections, data and timeouts */
        fd_set fds; FD_ZERO(&fds);
        int maxfd = server;
        FD_SET(server, &fds);
        if (client >= 0) { FD_SET(client, &fds); if (client > maxfd) maxfd = client; }
        struct timeval tv = {1, 0};
        int r = select(maxfd + 1, &fds, NULL, NULL, &tv);
        if (r < 0) { perror("select"); break; }

        /* New connection */
        if (FD_ISSET(server, &fds)) {
            struct sockaddr_in peer; socklen_t pl = sizeof peer;
            int c = accept(server, (struct sockaddr *)&peer, &pl);
            if (c >= 0) {
                if (client >= 0) close(client);          /* only one client: replace it */
                client = c; len = 0;
                printf("접속: %s\n", inet_ntoa(peer.sin_addr));
                fflush(stdout);
            }
        }

        /* Receive data; each line ending in \n is one message */
        if (client >= 0 && FD_ISSET(client, &fds)) {
            ssize_t n = recv(client, buf + len, sizeof buf - 1 - len, 0);
            if (n <= 0) {
                printf("접속 끊김\n"); fflush(stdout);
                close(client); client = -1; len = 0;
            } else {
                len += n; buf[len] = '\0';
                char *start = buf, *nl;
                while ((nl = strchr(start, '\n')) != NULL) {
                    *nl = '\0';
                    handle_line(start);
                    start = nl + 1;
                }
                len = strlen(start);                      /* keep the incomplete tail */
                memmove(buf, start, len + 1);
                if (len >= sizeof buf - 1) len = 0;       /* drop overlong lines */
            }
        }

        check_timeouts();
    }
    return 0;
}
