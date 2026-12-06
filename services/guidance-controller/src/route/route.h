#ifndef ROUTE_H
#define ROUTE_H

#include "config/config.h"

#define INF 1e9

enum { NORMAL = 0,
       OBSTACLE = 1,
       FIRE = 2,
       UNKNOWN = 3 };

#define ADMIN_MAX 16
typedef struct {
    int x1, y1, x2, y2;
} Edge;

typedef struct {
    int state[MAX_WATCH];
    Edge admin[ADMIN_MAX];
    int admin_n;
} Hazards;

void route_clear(Hazards* h);

#define NO_ROUTE (-1)
typedef struct {
    int dir;
    int exit;
    double cost;
} GuideRoute;

typedef struct {
    GuideRoute guide[MAX_GUIDE];
    double dist[MAX_H][MAX_W];
} Guidance;

void route_compute(const Layout* l, const Policy* p, const Hazards* h, Guidance* out);

void route_print_dist(const Layout* l, const Hazards* h, const Guidance* g);
void route_print_guides(const Layout* l, const Guidance* g);

#endif
