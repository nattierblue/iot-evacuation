CC = gcc
CFLAGS = -Wall -Wextra -O2 -Wno-format-truncation -D_DEFAULT_SOURCE -Isrc
EVAC_ROOT := $(abspath $(CURDIR)/../..)
CFLAGS += -DEVAC_ROOT='"$(EVAC_ROOT)"'
SQLITE = -lsqlite3
WIRING = -lwiringPi

CORE    = src/config/site.c src/config/config.c src/config/devices.c src/route/route.c src/store/store.c
APP     = src/app/main.c src/app/node.c src/app/monitor.c src/app/server.c src/app/command.c \
          src/app/status.c src/app/events.c src/app/screen.c src/app/testmode.c
TOOL    = tools/evacctl.c tools/link.c tools/cmd_test.c
LED     = src/drivers/led.c
LCD     = src/drivers/lcd_sign.c
HDRS    = $(wildcard src/*/*.h tools/*.h)

all: evacctl evacd

evacctl: $(TOOL) $(CORE) $(HDRS)
	$(CC) $(CFLAGS) $(TOOL) $(CORE) -o $@ $(SQLITE)

evacd: $(APP) $(CORE) $(LED) $(LCD) $(HDRS)
	$(CC) $(CFLAGS) $(APP) $(CORE) $(LED) $(LCD) -o $@ $(SQLITE) $(WIRING)

clean:
	rm -f evacctl evacd

.PHONY: all clean