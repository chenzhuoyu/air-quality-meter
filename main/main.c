#include <stdint.h>
#include <stdio.h>
#include <sys/unistd.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_log_timestamp.h"
#include "hal/uart_types.h"
#include "portmacro.h"
#include "soc/clk_tree_defs.h"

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

void app_main() {
    ESP_LOGI("main", "Initializing ...");
    uart0_init();

    /* wait for sensor to ready */
    while (!mhz19_disable_abc()) {
        ESP_LOGI("main", "Sensor is not ready yet, try again later");
        usleep(1000000);
    }

    /* main event loop */
    for (;;) {
        int co2, temp;
        double time = (double)esp_log_timestamp() / 1000.0;
        if (mhz19_read_all(&co2, &temp)) {
            printf("[%.2f] CO2: %d ppm, temperature: %d °C\n", time, co2, temp);
        } else {
            printf("[%.2f] CO2: ? ppm, temperature: ? °C\n", time);
        }
        usleep(1000000);
    }
}
