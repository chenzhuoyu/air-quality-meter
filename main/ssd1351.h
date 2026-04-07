#ifndef SSD1351_H
#define SSD1351_H

#include "esp_err.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_types.h"

esp_err_t esp_lcd_new_panel_ssd1351(
    const esp_lcd_panel_io_handle_t    io,
    const esp_lcd_panel_dev_config_t * cfg,
    esp_lcd_panel_handle_t           * panel
);

#endif /* SSD1351_H */