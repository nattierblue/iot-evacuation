#include "drivers/lcd_sign.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <wiringPi.h>
#include <wiringPiI2C.h>

#include "config/config.h"
#include "route/route.h"

#define RS          0x01
#define EN          0x04
#define BACKLIGHT   0x08

#define CMD_CLEAR   0x01
#define CMD_LINE1   0x80
#define CMD_LINE2   0xC0
#define CMD_CHARDEF 0x40

static const Config* cfg;
static int lcd_fd[MAX_LCD];
static int lcd_addr[MAX_LCD];

static const int LCD_ADDRS[] = {0x27, 0x3F};
#define ADDR_N ((int)(sizeof LCD_ADDRS / sizeof LCD_ADDRS[0]))

static const unsigned char ARROW_CHAR[4][8] = {
    {0x04, 0x0E, 0x15, 0x04, 0x04, 0x04, 0x04, 0x00},
    {0x04, 0x04, 0x04, 0x04, 0x15, 0x0E, 0x04, 0x00},
    {0x00, 0x04, 0x08, 0x1F, 0x08, 0x04, 0x00, 0x00},
    {0x00, 0x04, 0x02, 0x1F, 0x02, 0x04, 0x00, 0x00},
};

static void lcd_send4(int fd, int bits) {
    wiringPiI2CWrite(fd, bits | BACKLIGHT | EN);
    delayMicroseconds(500);
    wiringPiI2CWrite(fd, bits | BACKLIGHT);
    delayMicroseconds(500);
}

static void lcd_byte(int fd, int value, int mode) {
    lcd_send4(fd, (value & 0xF0) | mode);
    lcd_send4(fd, ((value << 4) & 0xF0) | mode);
}

static void lcd_clear(int fd) {
    lcd_byte(fd, CMD_CLEAR, 0);
    delay(2);
}

static void lcd_goto(int fd, int col, int row) {
    if (row == 0) {
        lcd_byte(fd, CMD_LINE1 + col, 0);
    } else {
        lcd_byte(fd, CMD_LINE2 + col, 0);
    }
}

static void lcd_print(int fd, const char* text) {
    for (int i = 0; text[i] != '\0'; i++) {
        lcd_byte(fd, text[i], RS);
    }
}

static void lcd_define_arrows(int fd) {
    lcd_byte(fd, CMD_CHARDEF, 0);
    for (int d = 0; d < 4; d++) {
        for (int r = 0; r < 8; r++) {
            lcd_byte(fd, ARROW_CHAR[d][r], RS);
        }
    }
}

static void lcd_start(int fd) {
    lcd_byte(fd, 0x33, 0);
    lcd_byte(fd, 0x32, 0);
    lcd_byte(fd, 0x28, 0);
    lcd_byte(fd, 0x0C, 0);
    lcd_byte(fd, 0x06, 0);
    lcd_define_arrows(fd);
    lcd_clear(fd);
}

static int addr_taken(int i, int addr) {
    for (int j = 0; j < i; j++) {
        if (lcd_fd[j] >= 0 && lcd_addr[j] == addr && strcmp(cfg->devices.lcds[j].bus, cfg->devices.lcds[i].bus) == 0) {
            return 1;
        }
    }
    return 0;
}

static int lcd_open(int i) {
    for (int a = 0; a < ADDR_N; a++) {
        int addr = cfg->devices.lcds[i].addr ? cfg->devices.lcds[i].addr : LCD_ADDRS[a];
        if (!addr_taken(i, addr)) {
            int fd = wiringPiI2CSetupInterface(cfg->devices.lcds[i].bus, addr);
            if (fd >= 0) {
                if (wiringPiI2CRead(fd) >= 0) {
                    lcd_addr[i] = addr;
                    return fd;
                }
                close(fd);
            }
        }
        if (cfg->devices.lcds[i].addr) {
            break;
        }
    }
    return -1;
}

static const char* banner = NULL;

static const char* alert_text(const Hazards* h) {
    if (banner) {
        return banner;
    }
    int fire = 0, blocked = 0, lost = 0;
    for (int i = 0; i < cfg->layout.watch_n; i++) {
        if (h->state[i] == FIRE) {
            fire = 1;
        } else if (h->state[i] == OBSTACLE) {
            blocked = 1;
        } else if (h->state[i] == UNKNOWN) {
            lost = 1;
        }
    }
    if (fire) {
        return "FIRE ALERT";
    }
    if (blocked) {
        return "PATH BLOCKED";
    }
    if (lost) {
        return "SENSOR LOST";
    }
    return "NORMAL";
}

static const GuideRoute* guide_for(const Guidance* now, const char* name) {
    int g = find_guide(&cfg->layout, name);
    return g >= 0 ? &now->guide[g] : NULL;
}

void lcd_init(const Config* c) {
    cfg = c;
    for (int i = 0; i < cfg->devices.lcd_n; i++) {
        lcd_fd[i] = lcd_open(i);
        if (lcd_fd[i] < 0) {
            printf("[LCD] %s (%s): no LCD on %s (skipped)\n", cfg->devices.lcds[i].id, cfg->devices.lcds[i].guide, cfg->devices.lcds[i].bus);
            continue;
        }
        lcd_start(lcd_fd[i]);
    }
}

int lcd_found(void) {
    int n = 0;
    if (!cfg) {
        return 0;
    }
    for (int i = 0; i < cfg->devices.lcd_n; i++) {
        if (lcd_fd[i] >= 0) {
            n++;
        }
    }
    return n;
}

void lcd_update(const Hazards* h, const Guidance* now) {
    if (!cfg) {
        return;
    }
    for (int i = 0; i < cfg->devices.lcd_n; i++) {
        int fd = lcd_fd[i];
        const GuideRoute* gd = guide_for(now, cfg->devices.lcds[i].guide);
        if (fd < 0 || !gd) {
            continue;
        }

        char line[17];
        lcd_clear(fd);
        lcd_goto(fd, 0, 0);
        if (gd->dir == NO_ROUTE) {
            snprintf(line, sizeof line, "%-2s NO SAFE ROUTE", cfg->devices.lcds[i].guide);
            lcd_print(fd, line);
            lcd_goto(fd, 0, 1);
            lcd_print(fd, "WAIT FOR HELP");
        } else {
            snprintf(line, sizeof line, "%-2s ", cfg->devices.lcds[i].guide);
            lcd_print(fd, line);
            lcd_byte(fd, gd->dir, RS);
            lcd_print(fd, " ");
            lcd_print(fd, cfg->layout.exits[gd->exit].label);
            lcd_goto(fd, 0, 1);
            lcd_print(fd, alert_text(h));
        }
    }
}

void lcd_show_offline(const Hazards* h, const Guidance* now) {
    banner = "SYSTEM OFF";
    lcd_update(h, now);
}

void lcd_set_banner(const char* text) {
    banner = text;
}

int lcd_present(int i) {
    return cfg && i >= 0 && i < cfg->devices.lcd_n && lcd_fd[i] >= 0;
}

int lcd_address(int i) {
    return lcd_present(i) ? lcd_addr[i] : 0;
}

void lcd_show_id(int i) {
    if (!lcd_present(i)) {
        return;
    }
    int fd = lcd_fd[i];
    char line[40];
    lcd_clear(fd);
    lcd_goto(fd, 0, 0);
    snprintf(line, sizeof line, "%s %s %s", cfg->devices.lcds[i].id, cfg->devices.lcds[i].guide, cfg->devices.lcds[i].bus + 5);
    line[16] = '\0';
    lcd_print(fd, line);
    lcd_goto(fd, 0, 1);
    snprintf(line, sizeof line, "addr 0x%02X ", lcd_addr[i]);
    lcd_print(fd, line);
    for (int d = 0; d < 4; d++) {
        lcd_byte(fd, d, RS);
    }
}
