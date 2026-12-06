#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>
#include <stdio.h>

#define MAX_W     40
#define MAX_H     30
#define MAX_WATCH 16
#define MAX_GUIDE 16
#define MAX_EXIT  8
#define NAME_LEN  16
#define TITLE_LEN 48
#define DESC_LEN  48

typedef struct {
    char id[NAME_LEN];
    char name[TITLE_LEN];
    int x, y;
} Point;

typedef struct {
    Point point;
    int base_dir;
    int exit;
    int installed;
} GuidePoint;

typedef struct {
    Point point;
    char label[17];
} ExitPoint;

typedef struct {
    int w, h;
    char map[MAX_H][MAX_W + 1];
    double cell_m;
    ExitPoint exits[MAX_EXIT];
    int exit_n;
    Point watches[MAX_WATCH];
    int watch_n;
    GuidePoint guides[MAX_GUIDE];
    int guide_n;
} Layout;

extern const int DIR_DX[4], DIR_DY[4];
extern const char* DIR_NAME[4];
extern const char* ARROW[4];
enum {
    DIR_UP = 0,
    DIR_DOWN = 1,
    DIR_LEFT = 2,
    DIR_RIGHT = 3
};

int is_corridor(const Layout* l, int x, int y);
int find_watch(const Layout* l, const char* id);
int find_guide(const Layout* l, const char* id);
int find_exit(const Layout* l, const char* id);

enum {
    LED_UP = 0,
    LED_DOWN = 1,
    LED_LEFT = 2,
    LED_RIGHT = 3,
    LED_RED = 4
};
extern const char* LED_KIND_NAME[5];

#define MAX_DET 32
typedef struct {
    char id[NAME_LEN];
    char point[NAME_LEN];
    char desc[DESC_LEN];
} DetConf;

#define MAX_SIGN 16
typedef struct {
    char id[NAME_LEN];
    char guide[NAME_LEN];
    char desc[DESC_LEN];
} SignConf;

#define MAX_LED 64
typedef struct {
    char id[NAME_LEN];
    char sign[NAME_LEN];
    char guide[NAME_LEN];
    int kind;
    int gpio;
} LedConf;

#define MAX_LCD 8
typedef struct {
    char id[NAME_LEN];
    char guide[NAME_LEN];
    char desc[DESC_LEN];
    char bus[32];
    int addr;
} LcdConf;

#define MAX_CAM 8
#define URL_LEN 128
typedef struct {
    char id[NAME_LEN];
    char point[NAME_LEN];
    char desc[DESC_LEN];
    char url[URL_LEN];
} CamConf;

typedef struct {
    DetConf dets[MAX_DET];
    int det_n;
    SignConf signs[MAX_SIGN];
    int sign_n;
    LedConf leds[MAX_LED];
    int led_n;
    LcdConf lcds[MAX_LCD];
    int lcd_n;
    CamConf cams[MAX_CAM];
    int cam_n;
} Devices;

int config_find_sign(const Devices* d, const char* id);
int config_has_led(const Devices* d, const char* guide, int kind);

#define SMOKE_MAX   8
#define MAX_CONTROL 4
#define MAX_DROP    10
typedef struct {
    int fire_block_r;
    double smoke_speed[SMOKE_MAX];
    int smoke_n;
    int tie_row;
    int port;
    int timeout;
    int gap;
    int recover;
    int drop_count;
    int drop_window;
    int stable;
    int test_idle;
    char control[MAX_CONTROL][16];
    int control_n;
} Policy;

typedef struct {
    Layout layout;
    Devices devices;
    Policy policy;
} Config;

void config_reset(Config* c);

void set_map(Config* c, double cell_m, const char* rows[], int h);
void add_exit(Config* c, const char* id, int x, int y, const char* name, const char* lcd);
void add_watch(Config* c, const char* id, int x, int y, const char* name);
void add_guide(Config* c, const char* id, int x, int y, int dir, const char* exit_id, const char* name);
void add_detector(Config* c, const char* id, const char* point, const char* desc);
void add_sign(Config* c, const char* id, const char* guide, const char* desc);
void add_led(Config* c, const char* id, const char* sign, int kind, int gpio);
void add_lcd(Config* c, const char* id, const char* guide, const char* bus, int addr, const char* desc);
void add_camera(Config* c, const char* id, const char* point, const char* url, const char* desc);
void add_control(Config* c, const char* ip);
int config_errors(void);

int site_load(Config* c);

void config_summary(const Config* c, char* buf, int n);

#endif
