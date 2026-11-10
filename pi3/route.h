/*
 * route.h - Public interface of the evacuation route calculator.
 *
 * To use a different building, edit the size constants below
 * and the building data at the top of route.c.
 */
#ifndef ROUTE_H
#define ROUTE_H

#include <time.h>

/* Building size */
#define W 14            /* columns, x = 0..13 */
#define H 10            /* rows, y = 0..9 (y grows downward) */
#define OBS_N 2         /* number of observation points (sensors) */
#define GUIDE_N 3       /* number of guide points (LEDs) */
#define EXIT_N 2        /* number of exits */
#define ADMIN_MAX 16    /* max number of admin-blocked segments */

#define INF 1e9         /* cost meaning "not passable" */

typedef struct { const char *name; int x, y; } Point;
typedef struct { int x1, y1, x2, y2; } Edge;    /* segment between two adjacent cells */

enum { NORMAL = 0, OBSTACLE = 1, FIRE = 2, UNKNOWN = 3 };

typedef struct {
    const Point where;
    int state;              /* NORMAL / OBSTACLE / FIRE / UNKNOWN */
    time_t last_seen;       /* time of the last message for this point */
} Sensor;

#define NO_ROUTE (-1)
typedef struct {
    const Point where;
    int dir;                /* 0=up 1=down 2=left 3=right, or NO_ROUTE */
    int exit_idx;           /* index into EXITS */
    double cost;            /* cost to that exit */
} Guide;

extern const Point EXITS[EXIT_N];
extern const char *ARROW[4];

/* Input: update these, then call compute_routes() */
extern Sensor sensors[OBS_N];
extern Edge admin[ADMIN_MAX];
extern int admin_n;

/* Output: filled by compute_routes() */
extern Guide guides[GUIDE_N];

int find_sensor(const char *name);                  /* index of sensor by name, -1 if none */
int set_sensor_state(const char *name, int state);  /* 1 on success, 0 if no such sensor */
void set_all_sensor_states(int state);

void compute_routes(void);

void print_dist_map(void);
void print_guides(void);

#endif
