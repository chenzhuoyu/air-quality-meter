#ifndef DISPLAY_H
#define DISPLAY_H

#include "esp_lcd_types.h"
#include "lvgl.h"

typedef struct display_s {
    lv_display_t            * disp;
    esp_lcd_panel_handle_t    panel;
    esp_lcd_panel_io_handle_t panel_io;
} display_t;

void display_init(display_t *display);
void display_init_lvgl(display_t *display);

#endif /* DISPLAY_H */