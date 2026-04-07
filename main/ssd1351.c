#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"

#include "ssd1351.h"
#include "va_args.h"

#define TAG                             "ssd1351"

#define SSD1351_CMD_SETCOLUMN           0x15
#define SSD1351_CMD_WRITEVRAM           0x5c
#define SSD1351_CMD_SETROW              0x75
#define SSD1351_CMD_SETREMAP            0xa0
#define SSD1351_CMD_STARTLINE           0xa1
#define SSD1351_CMD_DISPLAYOFFSET       0xa2
#define SSD1351_CMD_NORMALDISPLAY       0xa6
#define SSD1351_CMD_INVERTDISPLAY       0xa7
#define SSD1351_CMD_FUNCTIONSELECT      0xab
#define SSD1351_CMD_DISPLAYOFF          0xae
#define SSD1351_CMD_DISPLAYON           0xaf
#define SSD1351_CMD_PRECHARGE           0xb1
#define SSD1351_CMD_CLOCKDIV            0xb3
#define SSD1351_CMD_SETVSL              0xb4
#define SSD1351_CMD_SETGPIO             0xb5
#define SSD1351_CMD_PRECHARGE2          0xb6
#define SSD1351_CMD_USEBUILTINLUT       0xb9
#define SSD1351_CMD_PRECHARGELEVEL      0xbb
#define SSD1351_CMD_VCOMH               0xbe
#define SSD1351_CMD_CONTRASTABC         0xc1
#define SSD1351_CMD_CONTRASTMASTER      0xc7
#define SSD1351_CMD_MUXRATIO            0xca
#define SSD1351_CMD_COMMANDLOCK         0xfd

#define io_tx_param(io, name, ...)          \
    ESP_RETURN_ON_ERROR(                    \
        esp_lcd_panel_io_tx_param(          \
            (io),                           \
            (name),                         \
            (uint8_t[]){ __VA_ARGS__ },     \
            VA_ARGS_COUNT(__VA_ARGS__)      \
        ),                                  \
        TAG,                                \
        "io tx param " #name " failed"      \
    )

typedef struct ssd1351_panel_s {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_t           base;
    gpio_num_t                reset;
    uint8_t                   remap;
    bool                      swap_xy;
} ssd1351_panel_t;

static esp_err_t panel_ssd1351_reset(esp_lcd_panel_t *panel);
static esp_err_t panel_ssd1351_init(esp_lcd_panel_t *panel);
static esp_err_t panel_ssd1351_del(esp_lcd_panel_t *panel);
static esp_err_t panel_ssd1351_draw_bitmap(esp_lcd_panel_t *panel, int x0, int y0, int x1, int y1, const void *data);
static esp_err_t panel_ssd1351_mirror(esp_lcd_panel_t *panel, bool x, bool y);
static esp_err_t panel_ssd1351_swap_xy(esp_lcd_panel_t *panel, bool swap);
static esp_err_t panel_ssd1351_disp_on_off(esp_lcd_panel_t *panel, bool on_off);

esp_err_t esp_lcd_new_panel_ssd1351(
    const esp_lcd_panel_io_handle_t    io,
    const esp_lcd_panel_dev_config_t * cfg,
    esp_lcd_panel_handle_t           * panel
) {
    ESP_RETURN_ON_FALSE(io && cfg && panel, ESP_ERR_INVALID_ARG, TAG, "invalid argument");
    ESP_RETURN_ON_FALSE(cfg->bits_per_pixel == 16, ESP_ERR_INVALID_ARG, TAG, "bpp must be 16");

    /* configure the reset line */
    if (cfg->reset_gpio_num >= 0) {
        gpio_config_t gpio = {
            .mode         = GPIO_MODE_OUTPUT,
            .pin_bit_mask = 1 << cfg->reset_gpio_num,
        };
        ESP_RETURN_ON_ERROR(gpio_config(&gpio), TAG, "configure GPIO for RST line failed");
        ESP_RETURN_ON_ERROR(gpio_set_level(cfg->reset_gpio_num, 1), TAG, "cannot init RST line");
    }

    /* allocate & initialize the panel context */
    ssd1351_panel_t *ssd1351 = malloc(sizeof(ssd1351_panel_t));
    memset(ssd1351, 0, sizeof(ssd1351_panel_t));
    ssd1351->reset = cfg->reset_gpio_num;
    ssd1351->remap = 0x64;
    ssd1351->io = io;

    /* install all the handlers */
    ssd1351->base.reset       = panel_ssd1351_reset;
    ssd1351->base.init        = panel_ssd1351_init;
    ssd1351->base.del         = panel_ssd1351_del;
    ssd1351->base.draw_bitmap = panel_ssd1351_draw_bitmap;
    ssd1351->base.mirror      = panel_ssd1351_mirror;
    ssd1351->base.swap_xy     = panel_ssd1351_swap_xy;
    ssd1351->base.disp_on_off = panel_ssd1351_disp_on_off;

    /* return the panel */
    *panel = &ssd1351->base;
    ESP_LOGD(TAG, "new ssd1351 panel at %p", ssd1351);
    return ESP_OK;
}

static esp_err_t panel_ssd1351_reset(esp_lcd_panel_t *panel) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    gpio_num_t reset = ssd1351->reset;

    /* no reset pin, do nothing */
    if (reset < 0) {
        return ESP_OK;
    }

    /* perform hardware reset */
    ESP_ERROR_CHECK(gpio_set_level(reset, 0));
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(gpio_set_level(reset, 1));
    vTaskDelay(pdMS_TO_TICKS(10));
    return ESP_OK;
}

static esp_err_t panel_ssd1351_init(esp_lcd_panel_t *panel) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    io_tx_param(ssd1351->io, SSD1351_CMD_COMMANDLOCK, 0x12);
    io_tx_param(ssd1351->io, SSD1351_CMD_DISPLAYOFF);
    io_tx_param(ssd1351->io, SSD1351_CMD_SETCOLUMN, 0x00, 0x7f);
    io_tx_param(ssd1351->io, SSD1351_CMD_SETROW, 0x00, 0x7f);
    io_tx_param(ssd1351->io, SSD1351_CMD_SETREMAP, ssd1351->remap);
    io_tx_param(ssd1351->io, SSD1351_CMD_STARTLINE, 0x20);
    io_tx_param(ssd1351->io, SSD1351_CMD_DISPLAYOFFSET, 0x00);
    io_tx_param(ssd1351->io, SSD1351_CMD_NORMALDISPLAY);
    io_tx_param(ssd1351->io, SSD1351_CMD_FUNCTIONSELECT, 0x01);
    io_tx_param(ssd1351->io, SSD1351_CMD_PRECHARGE, 0x82);
    io_tx_param(ssd1351->io, SSD1351_CMD_CLOCKDIV, 0xd1);
    io_tx_param(ssd1351->io, SSD1351_CMD_SETVSL, 0xa0, 0xb5, 0x55);
    io_tx_param(ssd1351->io, SSD1351_CMD_SETGPIO, 0x00);
    io_tx_param(ssd1351->io, SSD1351_CMD_PRECHARGE2, 0x08);
    io_tx_param(ssd1351->io, SSD1351_CMD_USEBUILTINLUT);
    io_tx_param(ssd1351->io, SSD1351_CMD_PRECHARGELEVEL, 0x17);
    io_tx_param(ssd1351->io, SSD1351_CMD_VCOMH, 0x05);
    io_tx_param(ssd1351->io, SSD1351_CMD_CONTRASTABC, 0x8a, 0x61, 0x8a);
    io_tx_param(ssd1351->io, SSD1351_CMD_CONTRASTMASTER, 0x0f);
    io_tx_param(ssd1351->io, SSD1351_CMD_MUXRATIO, 0x7f);
    return ESP_OK;
}

static esp_err_t panel_ssd1351_del(esp_lcd_panel_t *panel) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    gpio_num_t reset = ssd1351->reset;

    /* reset the RST pin if any */
    if (reset >= 0) {
        gpio_reset_pin(reset);
    }

    /* destroy the context */
    ESP_LOGD(TAG, "del ssd1351 panel at %p", ssd1351);
    free(ssd1351);
    return ESP_OK;
}

static esp_err_t panel_ssd1351_draw_bitmap(esp_lcd_panel_t *panel, int x0, int y0, int x1, int y1, const void *data) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    esp_lcd_panel_io_handle_t io = ssd1351->io;

    /* swap X and Y if needed */
    if (ssd1351->swap_xy) {
        int t;
        t = x0, x0 = y0, y0 = t;
        t = x1, x1 = y1, y1 = t;
    }

    /* set column & row ranges */
    io_tx_param(io, SSD1351_CMD_SETCOLUMN, x0 & 0x7f, (x1 - 1) & 0x7f);
    io_tx_param(io, SSD1351_CMD_SETROW, y0 & 0x7f, (y1 - 1) & 0x7f);

    /* send all the pixels */
    size_t len = (x1 - x0) * (y1 - y0) * 2;
    esp_err_t err = esp_lcd_panel_io_tx_color(io, SSD1351_CMD_WRITEVRAM, data, len);
    ESP_RETURN_ON_ERROR(err, TAG, "io tx color failed");
    return ESP_OK;
}

static esp_err_t panel_ssd1351_mirror(esp_lcd_panel_t *panel, bool x, bool y) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    ssd1351->remap &= ~0x12;
    ssd1351->remap |= x ? 0x02 : 0x00;
    ssd1351->remap |= y ? 0x10 : 0x00;
    io_tx_param(ssd1351->io, SSD1351_CMD_SETREMAP, ssd1351->remap);
    return ESP_OK;
}

static esp_err_t panel_ssd1351_swap_xy(esp_lcd_panel_t *panel, bool swap) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    ssd1351->remap &= 0xfe;
    ssd1351->remap |= swap ? 0x01 : 0x00;
    ssd1351->swap_xy = swap;
    io_tx_param(ssd1351->io, SSD1351_CMD_SETREMAP, ssd1351->remap);
    return ESP_OK;
}

static esp_err_t panel_ssd1351_disp_on_off(esp_lcd_panel_t *panel, bool on_off) {
    ssd1351_panel_t *ssd1351 = __containerof(panel, ssd1351_panel_t, base);
    io_tx_param(ssd1351->io, on_off ? SSD1351_CMD_DISPLAYON : SSD1351_CMD_DISPLAYOFF);
    return ESP_OK;
}
