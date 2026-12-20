#include "config/config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef EVAC_ROOT
#define SITE_DIR EVAC_ROOT "/config/site/"
#else
#define SITE_DIR "../../config/site/"
#endif

static int bad = 0;

static char map_buf[MAX_H][MAX_W + 2];
static const char* rows[MAX_H];

static void bad_line(const char* file, int n, const char* text) {
    printf("[설정 오류] %s:%d  %s\n", file, n, text);
    bad++;
}

static void bad_item(const char* what, const char* id) {
    printf("[설정 오류] %s: %s\n", what, id);
    bad++;
}

static char* trim(char* s) {
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    char* end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t')) {
        end--;
    }
    *end = '\0';
    return s;
}

static int word_index(const char* word, const char* names[], int n) {
    for (int i = 0; i < n; i++) {
        if (strcmp(word, names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

static int handle_line(Config* c, char* s) {
    char none[1] = "";
    char* desc = none;
    char* extra = none;

    char* bar = strchr(s, '|');
    if (bar != NULL) {
        *bar = '\0';
        desc = bar + 1;
        char* bar2 = strchr(desc, '|');
        if (bar2 != NULL) {
            *bar2 = '\0';
            extra = trim(bar2 + 1);
        }
        desc = trim(desc);
    }
    s = trim(s);

    char key[16], a[16], b[16], w[128];
    int x, y, v;

    if (sscanf(s, "%15s", key) != 1) {
        return 1;
    }

    if (strcmp(key, "EXIT") == 0) {
        if (sscanf(s, "%*s %15s %d %d", a, &x, &y) != 3) {
            return 1;
        }
        add_exit(c, a, x, y, desc, extra);
        return 0;
    }
    if (strcmp(key, "WATCH") == 0) {
        if (sscanf(s, "%*s %15s %d %d", a, &x, &y) != 3) {
            return 1;
        }
        add_watch(c, a, x, y, desc);
        return 0;
    }
    if (strcmp(key, "GUIDE") == 0) {
        if (sscanf(s, "%*s %15s %d %d %15s %15s", a, &x, &y, w, b) != 5) {
            return 1;
        }
        int dir = word_index(w, DIR_NAME, 4);
        if (dir < 0) {
            return 1;
        }
        add_guide(c, a, x, y, dir, b, desc);
        return 0;
    }

    if (strcmp(key, "DETECTOR") == 0) {
        if (sscanf(s, "%*s %15s %15s", a, b) != 2) {
            return 1;
        }
        add_detector(c, a, b, desc);
        return 0;
    }
    if (strcmp(key, "SIGN") == 0) {
        if (sscanf(s, "%*s %15s %15s", a, b) != 2) {
            return 1;
        }
        add_sign(c, a, b, desc);
        return 0;
    }
    if (strcmp(key, "LED") == 0) {
        if (sscanf(s, "%*s %15s %15s %15s %d", a, b, w, &v) != 4) {
            return 1;
        }
        int kind = word_index(w, LED_KIND_NAME, 5);
        if (kind < 0) {
            return 1;
        }
        add_led(c, a, b, kind, v);
        return 0;
    }
    if (strcmp(key, "LCD") == 0) {
        v = 0;
        if (sscanf(s, "%*s %15s %15s %127s %i", a, b, w, &v) < 3) {
            return 1;
        }
        add_lcd(c, a, b, w, v, desc);
        return 0;
    }
    if (strcmp(key, "CAMERA") == 0) {
        if (sscanf(s, "%*s %15s %15s %127s", a, b, w) != 3) {
            return 1;
        }
        add_camera(c, a, b, w, desc);
        return 0;
    }

    Policy* p = &c->policy;
    int* target = NULL;
    if (strcmp(key, "FIRE_BLOCK") == 0) {
        target = &p->fire_block_r;
    } else if (strcmp(key, "TIE_ROW") == 0) {
        target = &p->tie_row;
    } else if (strcmp(key, "PORT") == 0) {
        target = &p->port;
    } else if (strcmp(key, "TIMEOUT") == 0) {
        target = &p->timeout;
    } else if (strcmp(key, "RECOVER") == 0) {
        target = &p->recover;
    } else if (strcmp(key, "GAP") == 0) {
        target = &p->gap;
    } else if (strcmp(key, "STABLE") == 0) {
        target = &p->stable;
    } else if (strcmp(key, "TEST_IDLE") == 0) {
        target = &p->test_idle;
    }
    if (target != NULL) {
        return sscanf(s, "%*s %d", target) == 1 ? 0 : 1;
    }

    if (strcmp(key, "CELL_M") == 0) {
        return sscanf(s, "%*s %lf", &c->layout.cell_m) == 1 ? 0 : 1;
    }
    if (strcmp(key, "DROP") == 0) {
        return sscanf(s, "%*s %d %d", &p->drop_count, &p->drop_window) == 2 ? 0 : 1;
    }
    if (strcmp(key, "SMOKE") == 0) {
        p->smoke_n = 0;
        char* tok = strtok(s + strlen(key), " \t");
        while (tok != NULL && p->smoke_n < SMOKE_MAX) {
            double speed = atof(tok);
            if (speed <= 0) {
                return 1;
            }
            p->smoke_speed[p->smoke_n++] = speed;
            tok = strtok(NULL, " \t");
        }
        return p->smoke_n > 0 ? 0 : 1;
    }
    if (strcmp(key, "CONTROL") == 0) {
        if (sscanf(s, "%*s %15s", a) != 1) {
            return 1;
        }
        add_control(c, a);
        return 0;
    }

    return 1;
}

static void read_conf(Config* c, const char* name) {
    char path[512];
    snprintf(path, sizeof path, "%s%s", SITE_DIR, name);

    FILE* f = fopen(path, "r");
    if (f == NULL) {
        bad_line(name, 0, "파일을 열 수 없음");
        return;
    }

    char line[256];
    int n = 0;
    int in_map = 0;
    int h = 0;
    while (fgets(line, sizeof line, f) != NULL) {
        n++;
        line[strcspn(line, "\r\n")] = '\0';

        if (in_map) {
            char* row = trim(line);
            if (strcmp(row, "END") == 0) {
                in_map = 0;
                if (h == 0) {
                    bad_line(name, n, "MAP 과 END 사이에 지도가 없음");
                } else {
                    set_map(c, c->layout.cell_m, rows, h);
                }
            } else if (h >= MAX_H || strlen(row) > MAX_W) {
                bad_line(name, n, "지도가 너무 큼");
            } else {
                strcpy(map_buf[h], row);
                rows[h] = map_buf[h];
                h++;
            }
            continue;
        }

        char* hash = strchr(line, '#');
        if (hash != NULL) {
            *hash = '\0';
        }
        char* s = trim(line);
        if (*s == '\0') {
            continue;
        }

        if (strcmp(s, "MAP") == 0) {
            in_map = 1;
            h = 0;
            continue;
        }

        char copy[256];
        strcpy(copy, s);
        if (handle_line(c, s) != 0) {
            bad_line(name, n, copy);
        }
    }
    if (in_map) {
        bad_line(name, n, "MAP 뒤에 END 가 없음");
    }
    fclose(f);
}

static void check_site(Config* c) {
    Layout* l = &c->layout;
    Devices* d = &c->devices;

    for (int i = 0; i < l->exit_n; i++) {
        if (!is_corridor(l, l->exits[i].point.x, l->exits[i].point.y)) {
            bad_item("벽 위에 있는 출구", l->exits[i].point.id);
        }
    }
    for (int i = 0; i < l->watch_n; i++) {
        if (!is_corridor(l, l->watches[i].x, l->watches[i].y)) {
            bad_item("벽 위에 있는 관찰 지점", l->watches[i].id);
        }
    }
    for (int i = 0; i < l->guide_n; i++) {
        if (!is_corridor(l, l->guides[i].point.x, l->guides[i].point.y)) {
            bad_item("벽 위에 있는 안내 지점", l->guides[i].point.id);
        }
    }

    for (int i = 0; i < d->det_n; i++) {
        if (find_watch(l, d->dets[i].point) < 0) {
            bad_item("없는 관찰 지점에 달린 감지 장치", d->dets[i].id);
        }
    }
    for (int i = 0; i < d->cam_n; i++) {
        if (find_watch(l, d->cams[i].point) < 0) {
            bad_item("없는 관찰 지점을 비추는 카메라", d->cams[i].id);
        }
    }
    for (int i = 0; i < d->lcd_n; i++) {
        if (find_guide(l, d->lcds[i].guide) < 0) {
            bad_item("없는 안내 지점에 달린 LCD", d->lcds[i].id);
        }
    }

    for (int i = 0; i < d->led_n; i++) {
        for (int j = i + 1; j < d->led_n; j++) {
            if (d->leds[i].gpio == d->leds[j].gpio) {
                bad_item("앞의 LED와 GPIO가 겹침", d->leds[j].id);
            }
        }
    }
}

int site_load(Config* c) {
    config_reset(c);
    bad = 0;

    read_conf(c, "map.conf");
    read_conf(c, "points.conf");
    read_conf(c, "devices.conf");
    read_conf(c, "policy.conf");

    if (c->layout.h == 0) {
        bad_line("map.conf", 0, "지도가 없음");
    } else {
        check_site(c);
    }
    return bad + config_errors();
}
