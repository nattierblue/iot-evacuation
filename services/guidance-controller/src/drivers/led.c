#include "drivers/led.h"

#include <stdio.h>
#include <string.h>
#include <wiringPi.h>

#include "config/config.h"
#include "route/route.h"

static const Config* cfg;

int led_init(const Config* c) {
    cfg = c;
    if (wiringPiSetupGpio() == -1) {
        return -1;
    }
    for (int k = 0; k < cfg->devices.led_n; k++) {
        pinMode(cfg->devices.leds[k].gpio, OUTPUT);
        digitalWrite(cfg->devices.leds[k].gpio, LOW);
    }
    return 0;
}

void led_lamp_test(void) {
    for (int k = 0; k < cfg->devices.led_n; k++) {
        digitalWrite(cfg->devices.leds[k].gpio, HIGH);
        delay(150);
        digitalWrite(cfg->devices.leds[k].gpio, LOW);
    }
}

void led_update(const Guidance* now) {
    for (int g = 0; g < cfg->layout.guide_n; g++) {
        const char* name = cfg->layout.guides[g].point.id;
        int dir = now->guide[g].dir;

        int on = (dir == NO_ROUTE) ? LED_RED : dir;
        if (!config_has_led(&cfg->devices, name, on)) {
            on = LED_RED;
        }

        for (int k = 0; k < cfg->devices.led_n; k++) {
            if (strcmp(cfg->devices.leds[k].guide, name) == 0) {
                digitalWrite(cfg->devices.leds[k].gpio, cfg->devices.leds[k].kind == on ? HIGH : LOW);
            }
        }
    }
}

int led_count(void) { return cfg->devices.led_n; }

void led_only(int k) {
    for (int j = 0; j < cfg->devices.led_n; j++) {
        digitalWrite(cfg->devices.leds[j].gpio, j == k ? HIGH : LOW);
    }
}
