#include "config/config.h"

#include <stdio.h>
#include <string.h>

const char* LED_KIND_NAME[5] = {"up", "down", "left", "right", "red"};
const int DIR_DX[4] = {0, 0, -1, 1};
const int DIR_DY[4] = {-1, 1, 0, 0};
const char* DIR_NAME[4] = {"up", "down", "left", "right"};
const char* ARROW[4] = {"↑", "↓", "←", "→"};

static int errors = 0;

static void site_error(const char* what, const char* id) {
    printf("[건물 정보 오류] %s: %s\n", what, id);
    errors++;
}

int is_corridor(const Layout* l, int x, int y) {
    if (x < 0 || x >= l->w || y < 0 || y >= l->h) {
        return 0;
    }
    return l->map[y][x] != '#';
}

int find_watch(const Layout* l, const char* id) {
    for (int i = 0; i < l->watch_n; i++) {
        if (strcmp(l->watches[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}

int find_guide(const Layout* l, const char* id) {
    for (int g = 0; g < l->guide_n; g++) {
        if (strcmp(l->guides[g].point.id, id) == 0) {
            return g;
        }
    }
    return -1;
}

int find_exit(const Layout* l, const char* id) {
    for (int e = 0; e < l->exit_n; e++) {
        if (strcmp(l->exits[e].point.id, id) == 0) {
            return e;
        }
    }
    return -1;
}

int config_find_sign(const Devices* d, const char* id) {
    for (int k = 0; k < d->sign_n; k++) {
        if (strcmp(d->signs[k].id, id) == 0) {
            return k;
        }
    }
    return -1;
}

int config_has_led(const Devices* d, const char* guide, int kind) {
    for (int k = 0; k < d->led_n; k++) {
        if (strcmp(d->leds[k].guide, guide) == 0 && d->leds[k].kind == kind) {
            return 1;
        }
    }
    return 0;
}

void config_reset(Config* c) {
    memset(c, 0, sizeof *c);
    errors = 0;
    c->layout.cell_m = 1.0;
    Policy* p = &c->policy;
    p->fire_block_r = 1;
    p->smoke_speed[0] = 0.3;
    p->smoke_speed[1] = 0.5;
    p->smoke_speed[2] = 0.8;
    p->smoke_n = 3;
    p->tie_row = -1;
    p->port = 5000;
    p->timeout = 5;
    p->gap = 2;
    p->recover = 3;
    p->drop_count = 3;
    p->drop_window = 60;
    p->stable = 30;
    p->test_idle = 600;
}

void config_summary(const Config* c, char* buf, int n) {
    snprintf(buf, n, "%dx%d칸, 출구 %d, 관찰 %d, 안내 %d, 감지 장치 %d, 유도등 %d, LCD %d", c->layout.w, c->layout.h, c->layout.exit_n, c->layout.watch_n, c->layout.guide_n,
             c->devices.det_n, c->devices.sign_n, c->devices.lcd_n);
}

void set_map(Config* c, double cell_m, const char* rows[], int h) {
    Layout* l = &c->layout;
    l->cell_m = cell_m;
    l->w = (int)strlen(rows[0]);
    l->h = 0;
    for (int y = 0; y < h; y++) {
        if (y >= MAX_H || (int)strlen(rows[y]) != l->w || l->w > MAX_W) {
            site_error("지도 줄의 길이가 첫 줄과 다르거나 지도가 너무 큼", rows[y]);
            return;
        }
        strcpy(l->map[l->h++], rows[y]);
    }
}

static void set_point(Point* p, const char* id, int x, int y, const char* name) {
    snprintf(p->id, sizeof p->id, "%s", id);
    snprintf(p->name, sizeof p->name, "%s", name[0] ? name : id);
    p->x = x;
    p->y = y;
}

void add_exit(Config* c, const char* id, int x, int y, const char* name, const char* lcd) {
    Layout* l = &c->layout;
    if (l->exit_n >= MAX_EXIT) {
        site_error("출구가 너무 많음", id);
        return;
    }

    ExitPoint* ep = &l->exits[l->exit_n];
    set_point(&ep->point, id, x, y, name);
    snprintf(ep->label, sizeof ep->label, "%.10s", lcd);

    l->exit_n++;
}

void add_watch(Config* c, const char* id, int x, int y, const char* name) {
    Layout* l = &c->layout;
    if (l->watch_n >= MAX_WATCH) {
        site_error("관찰 지점이 너무 많음", id);
        return;
    }

    set_point(&l->watches[l->watch_n], id, x, y, name);

    l->watch_n++;
}

void add_guide(Config* c, const char* id, int x, int y, int dir, const char* exit_id, const char* name) {
    Layout* l = &c->layout;
    if (l->guide_n >= MAX_GUIDE) {
        site_error("안내 지점이 너무 많음", id);
        return;
    }

    GuidePoint* gp = &l->guides[l->guide_n];
    set_point(&gp->point, id, x, y, name);
    gp->base_dir = dir;
    gp->exit = find_exit(l, exit_id);
    if (gp->exit < 0) {
        site_error("안내 지점이 가리키는 출구가 없음 (출구를 먼저 추가했는지 확인)", id);
    }
    gp->installed = 0;

    l->guide_n++;
}

void add_detector(Config* c, const char* id, const char* point, const char* desc) {
    Devices* devices = &c->devices;
    if (devices->det_n >= MAX_DET) {
        site_error("감지 장치가 너무 많음", id);
        return;
    }

    DetConf* d = &devices->dets[devices->det_n];
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->point, sizeof d->point, "%s", point);
    snprintf(d->desc, sizeof d->desc, "%s", desc);

    devices->det_n++;
}

void add_sign(Config* c, const char* id, const char* guide, const char* desc) {
    Devices* devices = &c->devices;
    if (devices->sign_n >= MAX_SIGN) {
        site_error("유도등이 너무 많음", id);
        return;
    }

    SignConf* d = &devices->signs[devices->sign_n];
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->guide, sizeof d->guide, "%s", guide);
    snprintf(d->desc, sizeof d->desc, "%s", desc);
    int g = find_guide(&c->layout, guide);
    if (g < 0) {
        site_error("유도등이 달린 안내 지점이 없음 (안내 지점을 먼저 추가했는지 확인)", id);
    } else {
        c->layout.guides[g].installed = 1;
    }

    devices->sign_n++;
}

void add_led(Config* c, const char* id, const char* sign, int kind, int gpio) {
    Devices* devices = &c->devices;
    if (devices->led_n >= MAX_LED) {
        site_error("LED가 너무 많음", id);
        return;
    }

    LedConf* d = &devices->leds[devices->led_n];
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->sign, sizeof d->sign, "%s", sign);
    int s = config_find_sign(devices, sign);
    if (s < 0) {
        site_error("LED가 속한 유도등이 없음 (유도등을 먼저 추가했는지 확인)", id);
    } else {
        strcpy(d->guide, devices->signs[s].guide);
    }
    d->kind = kind;
    d->gpio = gpio;

    devices->led_n++;
}

void add_lcd(Config* c, const char* id, const char* guide, const char* bus, int addr, const char* desc) {
    Devices* devices = &c->devices;
    if (devices->lcd_n >= MAX_LCD) {
        site_error("LCD가 너무 많음", id);
        return;
    }

    LcdConf* d = &devices->lcds[devices->lcd_n];
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->guide, sizeof d->guide, "%s", guide);
    snprintf(d->bus, sizeof d->bus, "%s", bus);
    d->addr = addr;
    snprintf(d->desc, sizeof d->desc, "%s", desc);

    devices->lcd_n++;
}

void add_camera(Config* c, const char* id, const char* point, const char* url, const char* desc) {
    Devices* devices = &c->devices;
    if (devices->cam_n >= MAX_CAM) {
        site_error("카메라가 너무 많음", id);
        return;
    }

    CamConf* d = &devices->cams[devices->cam_n];
    snprintf(d->id, sizeof d->id, "%s", id);
    snprintf(d->point, sizeof d->point, "%s", point);
    snprintf(d->url, sizeof d->url, "%s", url);
    snprintf(d->desc, sizeof d->desc, "%s", desc);

    devices->cam_n++;
}

void add_control(Config* c, const char* ip) {
    Policy* p = &c->policy;
    if (p->control_n >= MAX_CONTROL) {
        site_error("조작 주소가 너무 많음", ip);
        return;
    }

    snprintf(p->control[p->control_n], sizeof p->control[0], "%s", ip);

    p->control_n++;
}

int config_errors(void) {
    return errors;
}
