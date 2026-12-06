#include "app/screen.h"

#include <stdio.h>

#include "app/monitor.h"
#include "app/node.h"
#include "config/config.h"

void screen_event(const char* ts, const char* msg) {
    printf("[%s] %s\n", ts, msg);
    fflush(stdout);
}

void screen_changed(const char* ts, const char* reason) {
    printf("\n[%s] %s  → ", ts, reason);
    for (int i = 0; i < node.cfg.layout.watch_n; i++) {
        printf("%s %s=%s", i ? "," : "", node.cfg.layout.watches[i].id, point_text(i));
        if (point_unstable(i)) {
            printf("(불안정)");
        }
    }
    printf("\n");
    for (int g = 0; g < node.cfg.layout.guide_n; g++) {
        const GuideRoute* r = &node.now.guide[g];
        if (!node.cfg.layout.guides[g].installed) {
            continue;
        }
        if (r->dir == NO_ROUTE) {
            printf("  %-2s 경로 없음\n", node.cfg.layout.guides[g].point.id);
        } else {
            printf("  %-2s %s %s (비용 %.0f)\n", node.cfg.layout.guides[g].point.id, ARROW[r->dir], node.cfg.layout.exits[r->exit].point.name, r->cost);
        }
    }
    fflush(stdout);
}
