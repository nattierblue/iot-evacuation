/*
 * route.c - Evacuation route calculation (runs on Pi 3).
 *
 * Steps:
 *   1. Movement cost between adjacent cells (blocked / near fire / admin-blocked)
 *   2. Dijkstra from the exits backward: cost from every cell to its nearest exit
 *   3. Each guide point points to the neighbor with the lowest (step cost + cell cost)
 */
#include <stdio.h>
#include <string.h>
#include "route.h"

/* ===== Building data ===== */

/* '#' = wall/room, anything else = corridor. 'E' only marks exits visually. */
static const char *MAP[H] = {
    "##############",
    "##############",
    "...........###",   /* row 2: north corridor */
    ".###.##.##.###",
    ".###.##.##.###",
    ".###.##.##.###",
    "..............",   /* row 6: south corridor */
    "####.########.",
    "####.########.",
    "####E########E",
};

/* Only positions are set here; states are set at startup. */
Sensor sensors[OBS_N]      = { {.where = {"X", 2, 6}}, {.where = {"Y", 4, 4}} };
Guide guides[GUIDE_N]      = { {.where = {"B", 0, 4}}, {.where = {"A1", 4, 2}}, {.where = {"A2", 7, 6}} };
const Point EXITS[EXIT_N]  = { {"정문", 4, 9}, {"비상구", 13, 9} };

/* Cells within FIRE_R steps of a fire cost FIRE_K per move */
#define FIRE_R 4
#define FIRE_K 3

/* Tie-break: add a tiny cost on TIE_ROW so equal routes always resolve the same way */
#define TIE_ROW 2
#define TIE_EPS 0.001

/* Direction index: 0=up 1=down 2=left 3=right */
static const int DX[4] = {0, 0, -1, 1};
static const int DY[4] = {-1, 1, 0, 0};
const char *ARROW[4] = {"↑", "↓", "←", "→"};

static int is_corridor(int x, int y) {
    if (x < 0 || x >= W || y < 0 || y >= H) return 0;
    return MAP[y][x] != '#';
}

/* ===== Current situation ===== */

Edge admin[ADMIN_MAX];
int admin_n;

int find_sensor(const char *name) {
    for (int i = 0; i < OBS_N; i++)
        if (strcmp(sensors[i].where.name, name) == 0) return i;
    return -1;
}

int set_sensor_state(const char *name, int state) {
    int i = find_sensor(name);
    if (i < 0) return 0;
    sensors[i].state = state;
    return 1;
}

void set_all_sensor_states(int state) {
    for (int i = 0; i < OBS_N; i++) sensors[i].state = state;
}

/* ===== Movement cost ===== */

static int fire_dist[H][W];     /* corridor distance to the nearest fire (1000 if none) */

/* BFS from every fire cell along corridors */
static void compute_fire_dist(void) {
    int qx[W * H], qy[W * H], head = 0, tail = 0;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) fire_dist[y][x] = 1000;
    for (int i = 0; i < OBS_N; i++)
        if (sensors[i].state == FIRE) {
            fire_dist[sensors[i].where.y][sensors[i].where.x] = 0;
            qx[tail] = sensors[i].where.x; qy[tail] = sensors[i].where.y; tail++;
        }
    while (head < tail) {
        int x = qx[head], y = qy[head]; head++;
        for (int d = 0; d < 4; d++) {
            int nx = x + DX[d], ny = y + DY[d];
            if (is_corridor(nx, ny) && fire_dist[ny][nx] > fire_dist[y][x] + 1) {
                fire_dist[ny][nx] = fire_dist[y][x] + 1;
                qx[tail] = nx; qy[tail] = ny; tail++;
            }
        }
    }
}

/* An observation point that is not NORMAL is impassable */
static int is_closed(int x, int y) {
    for (int i = 0; i < OBS_N; i++)
        if (sensors[i].where.x == x && sensors[i].where.y == y && sensors[i].state != NORMAL) return 1;
    return 0;
}

/* Admin-blocked segments work in both directions */
static int is_admin_blocked(int x1, int y1, int x2, int y2) {
    for (int i = 0; i < admin_n; i++) {
        Edge e = admin[i];
        if ((e.x1 == x1 && e.y1 == y1 && e.x2 == x2 && e.y2 == y2) ||
            (e.x1 == x2 && e.y1 == y2 && e.x2 == x1 && e.y2 == y1)) return 1;
    }
    return 0;
}

/* Cost of one step from (x1,y1) to (x2,y2); INF if impassable */
static double move_cost(int x1, int y1, int x2, int y2) {
    if (!is_corridor(x2, y2)) return INF;
    if (is_closed(x1, y1) || is_closed(x2, y2)) return INF;
    if (is_admin_blocked(x1, y1, x2, y2)) return INF;
    double c = 1;
    int near = fire_dist[y1][x1] < fire_dist[y2][x2] ? fire_dist[y1][x1] : fire_dist[y2][x2];
    if (near < FIRE_R) c = FIRE_K;
    if (y1 == TIE_ROW && y2 == TIE_ROW) c += TIE_EPS;
    return c;
}

/* ===== Dijkstra (from exits backward) ===== */

static double dist[H][W];   /* cost from each cell to its nearest exit */
static int exit_of[H][W];   /* which exit that is (index into EXITS, -1 if none) */

static void dijkstra(void) {
    int done[H][W] = {0};
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) { dist[y][x] = INF; exit_of[y][x] = -1; }
    for (int e = 0; e < EXIT_N; e++) {
        dist[EXITS[e].y][EXITS[e].x] = 0;
        exit_of[EXITS[e].y][EXITS[e].x] = e;
    }
    while (1) {
        /* Pick the unfinished cell with the lowest cost (linear scan is enough for 140 cells) */
        int bx = -1, by = -1; double best = INF;
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                if (!done[y][x] && dist[y][x] < best) { best = dist[y][x]; bx = x; by = y; }
        if (bx < 0) break;
        done[by][bx] = 1;
        /* Relax neighbors; cost is for moving from the neighbor into this cell */
        for (int d = 0; d < 4; d++) {
            int nx = bx + DX[d], ny = by + DY[d];
            if (!is_corridor(nx, ny) || done[ny][nx]) continue;
            double c = move_cost(nx, ny, bx, by);
            if (c >= INF) continue;
            if (dist[by][bx] + c < dist[ny][nx]) {
                dist[ny][nx] = dist[by][bx] + c;
                exit_of[ny][nx] = exit_of[by][bx];
            }
        }
    }
}

/* ===== Guide direction ===== */

static int guide_direction(int gx, int gy, double *total, int *exit_idx) {
    int best_d = NO_ROUTE; double best = INF;
    for (int d = 0; d < 4; d++) {
        int nx = gx + DX[d], ny = gy + DY[d];
        double c = move_cost(gx, gy, nx, ny);
        if (c >= INF || dist[ny][nx] >= INF) continue;
        if (c + dist[ny][nx] < best) { best = c + dist[ny][nx]; best_d = d; *exit_idx = exit_of[ny][nx]; }
    }
    *total = best;
    return best_d;
}

/* ===== Public functions ===== */

/* Call this whenever any state changes */
void compute_routes(void) {
    compute_fire_dist();
    dijkstra();
    for (int g = 0; g < GUIDE_N; g++) {
        Guide *gd = &guides[g];
        gd->exit_idx = -1;
        gd->dir = guide_direction(gd->where.x, gd->where.y, &gd->cost, &gd->exit_idx);
    }
}

void print_dist_map(void) {
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            if (!is_corridor(x, y)) printf("  .");
            else if (is_closed(x, y)) printf(" XX");
            else if (dist[y][x] >= INF) printf("  -");
            else printf("%3.0f", dist[y][x]);
        }
        printf("\n");
    }
}

void print_guides(void) {
    for (int g = 0; g < GUIDE_N; g++) {
        const Guide *gd = &guides[g];
        if (gd->dir == NO_ROUTE) printf("  %-2s 경로 없음\n", gd->where.name);
        else printf("  %-2s %s %s (비용 %.0f)\n", gd->where.name, ARROW[gd->dir], EXITS[gd->exit_idx].name, gd->cost);
    }
}
