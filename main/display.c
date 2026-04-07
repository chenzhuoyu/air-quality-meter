#include <assert.h>

#include "display/lv_display.h"
#include "esp_lcd_panel_ops.h"
#include "lvgl.h"
#include "esp_lvgl_port.h"

#include "display.h"
#include "misc/lv_color.h"
#include "ssd1351.h"

#define LCD_SPI         SPI2_HOST
#define LCD_DIN         10
#define LCD_CLK         8
#define LCD_RST         4
#define LCD_DC          3
#define LCD_CS          2

#define LCD_BITS        16
#define LCD_WIDTH       128
#define LCD_HEIGHT      128
#define LCD_CLK_FREQ    10 * 1000 * 1000

void display_init(display_t *display) {
    const spi_bus_config_t spi = {
        .mosi_io_num     = LCD_DIN,
        .miso_io_num     = -1,
        .sclk_io_num     = LCD_CLK,
        .data2_io_num    = -1,
        .data3_io_num    = -1,
        .data4_io_num    = -1,
        .data5_io_num    = -1,
        .data6_io_num    = -1,
        .data7_io_num    = -1,
        .max_transfer_sz = LCD_WIDTH * LCD_HEIGHT * LCD_BITS / 8,
    };
    const esp_lcd_panel_dev_config_t panel_dev = {
        .bits_per_pixel = LCD_BITS,
        .reset_gpio_num = LCD_RST,
    };
    const esp_lcd_panel_io_spi_config_t panel_io = {
        .cs_gpio_num       = LCD_CS,
        .dc_gpio_num       = LCD_DC,
        .spi_mode          = 0,
        .pclk_hz           = LCD_CLK_FREQ,
        .trans_queue_depth = 10,
        .lcd_cmd_bits      = 8,
        .lcd_param_bits    = 8,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI, &spi, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_SPI, &panel_io, &display->panel_io));
    ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1351(display->panel_io, &panel_dev, &display->panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(display->panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(display->panel));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(display->panel, true));
}

void display_init_lvgl(display_t *display) {
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle      = display->panel_io,
        .panel_handle   = display->panel,
        .buffer_size    = LCD_WIDTH * LCD_HEIGHT * LCD_BITS / 8,
        .double_buffer  = true,
        .hres           = 128,
        .vres           = 128,
        .color_format   = LV_COLOR_FORMAT_RGB565,
        .flags          = { .swap_bytes = true },
    };
    const lvgl_port_cfg_t lvgl_cfg = {
        .task_priority      = 5,
        .task_stack         = 8192,
        .task_affinity      = -1,
        .task_max_sleep_ms  = 500,
        .task_stack_caps    = MALLOC_CAP_INTERNAL | MALLOC_CAP_DEFAULT,
        .timer_period_ms    = 5,
    };
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));
    display->disp = lvgl_port_add_disp(&disp_cfg);
    assert(display->disp != NULL && "cannot create LVGL display");
    lv_display_set_rotation(display->disp, LV_DISPLAY_ROTATION_270);
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), LV_PART_MAIN);
    lv_obj_remove_flag(lv_screen_active(), LV_OBJ_FLAG_SCROLLABLE);
}