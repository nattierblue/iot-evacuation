/*
 * route_test.c - Runs the five demo scenarios and prints the guide directions.
 *
 * Build: gcc route_test.c route.c -o route_test
 */
#include <stdio.h>
#include "route.h"

int main(void) {
    const char *names[5] = {"0 평상시", "1 X 장애물", "2 X·Y 장애물", "3 X 장애물 + Y 화재", "4 + 관리자 위험 지정"};
    int xs[5] = {NORMAL, OBSTACLE, OBSTACLE, OBSTACLE, OBSTACLE};
    int ys[5] = {NORMAL, NORMAL, OBSTACLE, FIRE, FIRE};
    Edge north[3] = {{4, 2, 5, 2}, {5, 2, 6, 2}, {6, 2, 7, 2}};   /* north corridor, columns 4-7 */

    for (int s = 0; s < 5; s++) {
        set_sensor_state("X", xs[s]);
        set_sensor_state("Y", ys[s]);
        admin_n = 0;
        if (s == 4) for (int i = 0; i < 3; i++) admin[admin_n++] = north[i];
        compute_routes();
        printf("== %s ==\n", names[s]);
        if (s <= 1) print_dist_map();
        print_guides();
    }
    return 0;
}
