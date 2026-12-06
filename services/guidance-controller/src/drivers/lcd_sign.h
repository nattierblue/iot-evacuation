#ifndef LCD_SIGN_H
#define LCD_SIGN_H

#include "config/config.h"
#include "route/route.h"

void lcd_init(const Config* c);
int lcd_found(void);
void lcd_update(const Hazards* h, const Guidance* now);
void lcd_set_banner(const char* text);
void lcd_show_offline(const Hazards* h, const Guidance* now);
int lcd_present(int i);
int lcd_address(int i);
void lcd_show_id(int i);

#endif
