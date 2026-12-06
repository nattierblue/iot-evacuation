#ifndef LED_H
#define LED_H

#include "config/config.h"
#include "route/route.h"

int led_init(const Config* c);
void led_update(const Guidance* now);
void led_lamp_test(void);
void led_only(int k);
int led_count(void);

#endif
