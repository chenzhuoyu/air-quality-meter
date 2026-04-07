#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/unistd.h>

#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "lvgl.h"

#include "display.h"
#include "misc/lv_color.h"

LV_FONT_DECLARE(unscii_16_full)

static volatile int _co2_ppm = 0;
static volatile int _temperature = 0;

static void uart0_init() {
    const uart_config_t uart = {
        .baud_rate  = 9600,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &uart));
    ESP_ERROR_CHECK(uart_set_pin(UART_NUM_0, 21, 20, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

static void uart0_flush() {
    uart_flush_input(UART_NUM_0);
}

static int uart0_exchange(uint8_t *buf, size_t len, int timeout_ms) {
    uart_write_bytes(UART_NUM_0, buf, len);
    return uart_read_bytes(UART_NUM_0, buf, len, timeout_ms / portTICK_PERIOD_MS);
}

static inline uint8_t mhz19_calc_cksum(const uint8_t *data) {
    uint8_t sum = 0;
    for (int i = 0; i < 8; i++) sum += data[i];
    return ~sum;
}

static bool mhz19_exchange(uint8_t *buf) {
    uint8_t sum;
    uint8_t cmd = buf[2];

    /* calculate the checksum */
    buf[8] = mhz19_calc_cksum(buf);
    uart0_flush();

    /* send the command, read response, and calculate the expected checksum */
    if (uart0_exchange(buf, 9, 1000) != 9 || buf[0] != 0xff || buf[1] != cmd) {
        ESP_LOGI("MH-Z19E", "invalid response, maybe the sensor is not ready");
        return false;
    }

    /* verify the checksum */
    if ((sum = mhz19_calc_cksum(buf)) == buf[8]) {
        return true;
    }

    /* checksum mismatch */
    ESP_LOGW("MH-Z19E", "checksum mismatch: %02x != %02x", buf[8], sum);
    return false;
}

static bool mhz19_read_all(int *co2, int *temp) {
    uint8_t buf[9] = { 0xff, 0x01, 0x86 };
    bool ok = mhz19_exchange(buf);
    *temp = ok ? buf[4] - 40 : -1;
    *co2 = ok ? __builtin_bswap16(*(uint16_t *)(buf + 2)) : -1;
    return ok;
}

static bool mhz19_disable_abc() {
    uint8_t buf[9] = { 0xff, 0x01, 0x79 };
    return mhz19_exchange(buf);
}

static const lv_color_t CO2_COLORS[] = {
    LV_COLOR_MAKE(0x00, 0xff, 0x00),    // 0 ~ 700 ppm
    LV_COLOR_MAKE(0xaa, 0xff, 0x00),    // 700 ~ 1000 ppm
    LV_COLOR_MAKE(0xff, 0xff, 0x00),    // 1000 ~ 1500 ppm
    LV_COLOR_MAKE(0xff, 0xa6, 0x00),    // 1500 ~ 2000 ppm
    LV_COLOR_MAKE(0xff, 0x00, 0x00),    // > 2000 ppm
};

static inline int co2_to_color_index(int ppm) {
    if (ppm <=  700) return 0;
    if (ppm <= 1000) return 1;
    if (ppm <= 1500) return 2;
    if (ppm <= 2000) return 3;
    return 4;
}

static void gui_task(void *) {
    lv_obj_t *co2_ppm = lv_label_create(lv_screen_active());
    lv_obj_t *co2_title = lv_label_create(lv_screen_active());
    lv_obj_t *temp_value = lv_label_create(lv_screen_active());
    lv_obj_t *temp_title = lv_label_create(lv_screen_active());

    /* label for CO2 title */
    lv_obj_set_style_text_color(co2_title, lv_color_white(), 0);
    lv_obj_set_style_text_font(co2_title, &lv_font_unscii_8, 0);
    lv_label_set_text_static(co2_title, "CO2 ppm");
    lv_obj_align(co2_title, LV_ALIGN_CENTER, 0, -40);

    /* label for CO2 PPM */
    lv_obj_set_style_text_font(co2_ppm, &lv_font_unscii_16, 0);
    lv_obj_align(co2_ppm, LV_ALIGN_CENTER, 0, -20);

    /* label for temperature title */
    lv_obj_set_style_text_color(temp_title, lv_color_white(), 0);
    lv_obj_set_style_text_font(temp_title, &lv_font_unscii_8, 0);
    lv_label_set_text_static(temp_title, "Temperature");
    lv_obj_align(temp_title, LV_ALIGN_CENTER, 0, 10);

    /* label for temperature value */
    lv_obj_set_style_text_color(temp_value, lv_color_white(), 0);
    lv_obj_set_style_text_font(temp_value, &unscii_16_full, 0);
    lv_obj_align(temp_value, LV_ALIGN_CENTER, 0, 30);

    /* main event loop */
    for (;; usleep(33000)) {
        lv_color_t co2_color = CO2_COLORS[co2_to_color_index(_co2_ppm)];
        lv_obj_set_style_text_color(co2_ppm, co2_color, 0);
        lv_label_set_text_fmt(co2_ppm, "%d", _co2_ppm);
        lv_label_set_text_fmt(temp_value, "%d°C", _temperature);
    }
}

static void sensor_task(void *) {
    for (;;) {
        while (!mhz19_disable_abc()) {
            ESP_LOGW("main", "Sensor is not ready yet, try again later");
            usleep(1000000);
        }
        for (int co2, temp; mhz19_read_all(&co2, &temp); usleep(1000000)) {
            _co2_ppm = co2;
            _temperature = temp;
        }
    }
}

void app_main() {
    static display_t DISPLAY;
    ESP_LOGI("main", "Initializing UART0 ...");
    uart0_init();
    ESP_LOGI("main", "Initializing SPI display module ...");
    display_init(&DISPLAY);
    ESP_LOGI("main", "Initializing LVGL ...");
    display_init_lvgl(&DISPLAY);
    ESP_LOGI("main", "Components initialized successfully.");
    xTaskCreate(gui_task, "Gui", 8192, NULL, 0, NULL);
    xTaskCreate(sensor_task, "Sensor", 2048, NULL, 5, NULL);
}
