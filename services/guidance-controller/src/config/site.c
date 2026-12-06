#include "config/config.h"

static const char* MAP[] = {
    "##############",
    "##############",
    "...........###",
    ".###.##.##.###",
    ".###.##.##.###",
    ".###.##.##.###",
    "..............",
    "####.########.",
    "####.########.",
    "####.########.",
};

int site_load(Config* c) {
    config_reset(c);
    set_map(c, 2.5, MAP, sizeof MAP / sizeof MAP[0]);

    add_exit(c, "E1", 4, 9, "정문", "MAIN EXIT");
    add_exit(c, "E2", 13, 9, "비상구", "EMERG EXIT");

    add_watch(c, "S1", 2, 6, "남쪽 복도 서편");
    add_watch(c, "S2", 4, 4, "중앙 통로");

    add_guide(c, "G1", 0, 4, DIR_DOWN, "E1", "교무실 앞");
    add_guide(c, "G2", 4, 2, DIR_DOWN, "E1", "북쪽 복도 갈림길");
    add_guide(c, "G3", 7, 6, DIR_LEFT, "E1", "남쪽 복도 중앙");
    add_guide(c, "G4", 0, 2, DIR_DOWN, "E1", "북쪽 복도 서쪽 끝");
    add_guide(c, "G5", 7, 2, DIR_DOWN, "E1", "북쪽 복도 중앙");
    add_guide(c, "G6", 10, 2, DIR_DOWN, "E2", "북쪽 복도 동쪽 끝");
    add_guide(c, "G7", 0, 6, DIR_RIGHT, "E1", "남쪽 복도 서쪽 끝");
    add_guide(c, "G8", 4, 6, DIR_DOWN, "E1", "정문 앞 네거리");
    add_guide(c, "G9", 10, 6, DIR_RIGHT, "E2", "남쪽 복도 동편 갈림길");
    add_guide(c, "G10", 13, 6, DIR_DOWN, "E2", "비상구 앞 모퉁이");

    add_detector(c, "US-01", "S1", "초음파 HC-SR04");
    add_detector(c, "TP-01", "S1", "온도 LM35");
    add_detector(c, "FL-01", "S1", "불꽃 HW-484");
    add_detector(c, "US-02", "S2", "초음파 HC-SR04");
    add_detector(c, "TP-02", "S2", "온도 LM35");
    add_detector(c, "FL-02", "S2", "불꽃 HW-484");

    add_sign(c, "SG-01", "G1", "LED 유도등");
    add_led(c, "LD-01", "SG-01", LED_UP, 18);
    add_led(c, "LD-02", "SG-01", LED_DOWN, 23);
    add_led(c, "LD-03", "SG-01", LED_RED, 24);

    add_sign(c, "SG-02", "G2", "LED 유도등");
    add_led(c, "LD-04", "SG-02", LED_DOWN, 25);
    add_led(c, "LD-05", "SG-02", LED_LEFT, 8);
    add_led(c, "LD-06", "SG-02", LED_RIGHT, 7);
    add_led(c, "LD-07", "SG-02", LED_RED, 12);

    add_sign(c, "SG-03", "G3", "LED 유도등");
    add_led(c, "LD-08", "SG-03", LED_RIGHT, 6);
    add_led(c, "LD-09", "SG-03", LED_UP, 13);
    add_led(c, "LD-10", "SG-03", LED_LEFT, 19);
    add_led(c, "LD-11", "SG-03", LED_RED, 26);

    add_lcd(c, "LC-01", "G1", "/dev/i2c-1", 0, "16x2 문자 LCD");
    add_lcd(c, "LC-02", "G2", "/dev/i2c-3", 0, "16x2 문자 LCD");
    add_lcd(c, "LC-03", "G3", "/dev/i2c-4", 0, "16x2 문자 LCD");

    add_camera(c, "CM-01", "S1", "http://172.20.10.12:8000/camera_A_latest.jpg", "웹캠 A");
    add_camera(c, "CM-02", "S2", "http://172.20.10.12:8000/camera_B_latest.jpg", "웹캠 B");

    Policy* p = &c->policy;
    p->fire_block_r = 1;
    p->smoke_speed[0] = 0.3;
    p->smoke_speed[1] = 0.5;
    p->smoke_speed[2] = 0.8;
    p->smoke_n = 3;
    p->tie_row = 2;
    p->port = 5000;
    p->timeout = 5;
    p->recover = 3;
    p->gap = 2;
    p->drop_count = 3;
    p->drop_window = 60;
    p->stable = 30;
    p->test_idle = 600;
    add_control(c, "172.20.10.14");

    return config_errors();
}
