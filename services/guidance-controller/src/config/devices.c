#include "config/devices.h"

#include <stdio.h>
#include <string.h>

#include "config/config.h"

int device_count(const Config* c) {
    return c->devices.det_n + c->devices.led_n + c->devices.lcd_n + c->devices.cam_n;
}

DeviceRef device_at(const Config* c, int n) {
    DeviceRef d = {"", DEV_NONE, -1};
    if (n >= 0 && n < c->devices.det_n) {
        d = (DeviceRef){c->devices.dets[n].id, DEV_DETECTOR, n};
    } else if (n >= c->devices.det_n && n < c->devices.det_n + c->devices.led_n) {
        d = (DeviceRef){c->devices.leds[n - c->devices.det_n].id, DEV_LED, n - c->devices.det_n};
    } else if (n >= c->devices.det_n + c->devices.led_n && n < c->devices.det_n + c->devices.led_n + c->devices.lcd_n) {
        d = (DeviceRef){c->devices.lcds[n - c->devices.det_n - c->devices.led_n].id, DEV_LCD, n - c->devices.det_n - c->devices.led_n};
    } else if (n >= c->devices.det_n + c->devices.led_n + c->devices.lcd_n && n < device_count(c)) {
        d = (DeviceRef){c->devices.cams[n - c->devices.det_n - c->devices.led_n - c->devices.lcd_n].id, DEV_CAMERA, n - c->devices.det_n - c->devices.led_n - c->devices.lcd_n};
    }
    return d;
}

DeviceRef device_find(const Config* c, const char* id) {
    for (int n = 0; n < device_count(c); n++) {
        DeviceRef d = device_at(c, n);
        if (strcmp(d.id, id) == 0) {
            return d;
        }
    }
    return device_at(c, -1);
}

const char* device_kind_ko(int kind) {
    return kind == DEV_DETECTOR ? "감지 장치" : kind == DEV_LED  ? "LED"
                                            : kind == DEV_LCD    ? "LCD"
                                            : kind == DEV_CAMERA ? "카메라"
                                                                 : "";
}

static const Point* device_point(const Config* c, DeviceRef d) {
    int i;
    if (d.kind == DEV_DETECTOR || d.kind == DEV_CAMERA) {
        const char* point = d.kind == DEV_DETECTOR ? c->devices.dets[d.index].point : c->devices.cams[d.index].point;
        return (i = find_watch(&c->layout, point)) >= 0 ? &c->layout.watches[i] : NULL;
    }
    const char* guide = d.kind == DEV_LED ? c->devices.leds[d.index].guide : d.kind == DEV_LCD ? c->devices.lcds[d.index].guide
                                                                                               : "";
    return (i = find_guide(&c->layout, guide)) >= 0 ? &c->layout.guides[i].point : NULL;
}

void device_where(const Config* c, DeviceRef d, char* buf, size_t n) {
    const Point* p = device_point(c, d);
    if (p) {
        snprintf(buf, n, "%s %s", p->id, p->name);
    } else {
        snprintf(buf, n, "?");
    }
}

void device_signature(const Config* c, DeviceRef d, char* buf, size_t n) {
    const Point* p = device_point(c, d);
    char place[64] = "?";
    if (p) {
        snprintf(place, sizeof place, "%s@%d,%d", p->id, p->x, p->y);
    }
    if (d.kind == DEV_DETECTOR) {
        snprintf(buf, n, "detector|%s", place);
    } else if (d.kind == DEV_LED) {
        const LedConf* l = &c->devices.leds[d.index];
        snprintf(buf, n, "led|%s|%s|%s|gpio%d", l->sign, place, LED_KIND_NAME[l->kind], l->gpio);
    } else if (d.kind == DEV_LCD) {
        snprintf(buf, n, "lcd|%s|%s|0x%02X", place, c->devices.lcds[d.index].bus, c->devices.lcds[d.index].addr);
    } else if (d.kind == DEV_CAMERA) {
        snprintf(buf, n, "camera|%s|%s", place, c->devices.cams[d.index].url);
    } else {
        buf[0] = '\0';
    }
}
