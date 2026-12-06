#include "route/route.h"

#include <stdio.h>
#include <string.h>

#define TIE_EPS 0.001

#define DX      DIR_DX
#define DY      DIR_DY

void route_clear(Hazards* h) {
    memset(h, 0, sizeof *h);
}

typedef struct {
    const Layout* l;
    const Policy* p;
    const Hazards* h;
    int fire_dist[MAX_H][MAX_W];
} Calc;

static void compute_fire_dist(Calc* k) {
    const Layout* l = k->l;
    int qx[MAX_W * MAX_H], qy[MAX_W * MAX_H], head = 0, tail = 0;
    for (int y = 0; y < l->h; y++) {
        for (int x = 0; x < l->w; x++) {
            k->fire_dist[y][x] = 1000;
        }
    }
    for (int i = 0; i < l->watch_n; i++) {
        if (k->h->state[i] == FIRE) {
            k->fire_dist[l->watches[i].y][l->watches[i].x] = 0;
            qx[tail] = l->watches[i].x;
            qy[tail] = l->watches[i].y;
            tail++;
        }
    }
    while (head < tail) {
        int x = qx[head], y = qy[head];
        head++;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (is_corridor(l, nx, ny) && k->fire_dist[ny][nx] > k->fire_dist[y][x] + 1) {
                k->fire_dist[ny][nx] = k->fire_dist[y][x] + 1;
                qx[tail] = nx;
                qy[tail] = ny;
                tail++;
            }
        }
    }
}

static int is_closed(const Layout* l, const Hazards* h, int x, int y) {
    for (int i = 0; i < l->watch_n; i++) {
        if (l->watches[i].x == x && l->watches[i].y == y && h->state[i] != NORMAL) {
            return 1;
        }
    }
    return 0;
}

static int is_admin_blocked(const Hazards* h, int x1, int y1, int x2, int y2) {
    for (int i = 0; i < h->admin_n; i++) {
        Edge e = h->admin[i];
        if ((e.x1 == x1 && e.y1 == y1 && e.x2 == x2 && e.y2 == y2) ||
            (e.x1 == x2 && e.y1 == y2 && e.x2 == x1 && e.y2 == y1)) {
            return 1;
        }
    }
    return 0;
}

static double move_cost(const Calc* k, int x1, int y1, int x2, int y2) {
    const Policy* p = k->p;
    if (!is_corridor(k->l, x2, y2)) {
        return INF;
    }
    if (is_closed(k->l, k->h, x1, y1) || is_closed(k->l, k->h, x2, y2)) {
        return INF;
    }
    if (is_admin_blocked(k->h, x1, y1, x2, y2)) {
        return INF;
    }
    double c = 1;
    int near = k->fire_dist[y1][x1] < k->fire_dist[y2][x2] ? k->fire_dist[y1][x1] : k->fire_dist[y2][x2];
    if (near <= p->fire_block_r) {
        return INF;
    }
    if (near <= p->fire_block_r + p->smoke_n) {
        c = 1.0 / p->smoke_speed[near - p->fire_block_r - 1];
    }
    if (y1 == p->tie_row && y2 == p->tie_row) {
        c += TIE_EPS;
    }
    return c;
}

static void dijkstra(const Calc* k, double dist[MAX_H][MAX_W], int exit_of[MAX_H][MAX_W]) {
    const Layout* l = k->l;
    int done[MAX_H][MAX_W] = {0};
    for (int y = 0; y < l->h; y++) {
        for (int x = 0; x < l->w; x++) {
            dist[y][x] = INF;
            exit_of[y][x] = -1;
        }
    }
    for (int e = 0; e < l->exit_n; e++) {
        dist[l->exits[e].point.y][l->exits[e].point.x] = 0;
        exit_of[l->exits[e].point.y][l->exits[e].point.x] = e;
    }
    while (1) {
        int bx = -1, by = -1;
        double best = INF;
        for (int y = 0; y < l->h; y++) {
            for (int x = 0; x < l->w; x++) {
                if (!done[y][x] && dist[y][x] < best) {
                    best = dist[y][x];
                    bx = x;
                    by = y;
                }
            }
        }
        if (bx < 0) {
            break;
        }
        done[by][bx] = 1;
        for (int d = 0; d < 4; d++) {
            int nx = bx + DX[d], ny = by + DY[d];
            if (!is_corridor(l, nx, ny) || done[ny][nx]) {
                continue;
            }
            double c = move_cost(k, nx, ny, bx, by);
            if (c >= INF) {
                continue;
            }
            if (dist[by][bx] + c < dist[ny][nx]) {
                dist[ny][nx] = dist[by][bx] + c;
                exit_of[ny][nx] = exit_of[by][bx];
            }
        }
    }
}

static int guide_direction(const Calc* k, double dist[MAX_H][MAX_W], int exit_of[MAX_H][MAX_W], int gx, int gy,
                           double* total, int* exit_idx) {
    int best_d = NO_ROUTE;
    double best = INF;
    for (int d = 0; d < 4; d++) {
        int nx = gx + DX[d], ny = gy + DY[d];
        double c = move_cost(k, gx, gy, nx, ny);
        if (c >= INF || dist[ny][nx] >= INF) {
            continue;
        }
        if (c + dist[ny][nx] < best) {
            best = c + dist[ny][nx];
            best_d = d;
            *exit_idx = exit_of[ny][nx];
        }
    }
    *total = best;
    return best_d;
}

void route_compute(const Layout* l, const Policy* p, const Hazards* h, Guidance* out) {
    static Calc k;
    static int exit_of[MAX_H][MAX_W];
    k.l = l;
    k.p = p;
    k.h = h;
    compute_fire_dist(&k);
    dijkstra(&k, out->dist, exit_of);
    int calm = (h->admin_n == 0);
    for (int i = 0; i < l->watch_n; i++) {
        calm = calm && (h->state[i] == NORMAL);
    }
    for (int g = 0; g < l->guide_n; g++) {
        GuideRoute* r = &out->guide[g];
        int gx = l->guides[g].point.x, gy = l->guides[g].point.y;
        if (calm) {
            int base_dir = l->guides[g].base_dir;
            r->dir = base_dir;
            r->exit = l->guides[g].exit;
            r->cost = 1 + out->dist[gy + DY[base_dir]][gx + DX[base_dir]];
        } else {
            r->exit = -1;
            r->dir = guide_direction(&k, out->dist, exit_of, gx, gy, &r->cost, &r->exit);
        }
    }
}

void route_print_dist(const Layout* l, const Hazards* h, const Guidance* g) {
    for (int y = 0; y < l->h; y++) {
        for (int x = 0; x < l->w; x++) {
            if (!is_corridor(l, x, y)) {
                printf("  .");
            } else if (is_closed(l, h, x, y)) {
                printf(" XX");
            } else if (g->dist[y][x] >= INF) {
                printf("  -");
            } else {
                printf("%3.0f", g->dist[y][x]);
            }
        }
        printf("\n");
    }
}

void route_print_guides(const Layout* l, const Guidance* g) {
    for (int i = 0; i < l->guide_n; i++) {
        const GuideRoute* r = &g->guide[i];
        if (r->dir == NO_ROUTE) {
            printf("  %-2s 경로 없음\n", l->guides[i].point.id);
        } else {
            printf("  %-2s %s %s (비용 %.0f)\n", l->guides[i].point.id, ARROW[r->dir], l->exits[r->exit].point.name, r->cost);
        }
    }
}
