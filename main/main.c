#include <stdio.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"

#define EX_UART_NUM UART_NUM_0
#define TEST_BAUD_RATE 2000000
#define TX_BUF_SIZE 4096

#define STATIC_TX_BUF_SIZE 2048

static const char *TAG = "csi-stream";

static uint8_t s_tx_buf[STATIC_TX_BUF_SIZE];

void wifi_csi_rx_cb(void *ctx, wifi_csi_info_t *info) {
    if (!info || !info->buf) {
        return;
    }

    // Prepare packet header
    // Format:
    // [0-3]   TIMESTAMP (uint32, micros)
    // [4]     RSSI (int8)
    // [5]     CHANNEL (uint8)
    // [6-7]   N_SUBCARRIERS (uint16)
    // [8...]  MAG (float * N)
    // [... ]  PHASE (float * N)

    uint32_t timestamp = (uint32_t)esp_timer_get_time();
    int8_t rssi = info->rx_ctrl.rssi;
    uint8_t channel = info->rx_ctrl.channel;
    
    int n_subcarriers = info->len / 2;
    int8_t *csi_data = (int8_t*)info->buf;

    uint32_t packet_size = 8 + (n_subcarriers * 4) + (n_subcarriers * 4);
    if (packet_size > STATIC_TX_BUF_SIZE) {
        return; 
    }

    uint8_t *ptr = s_tx_buf;
    memcpy(ptr, &timestamp, 4); ptr += 4;
    memcpy(ptr, &rssi, 1);      ptr += 1;
    memcpy(ptr, &channel, 1);   ptr += 1;
    memcpy(ptr, &n_subcarriers, 2); ptr += 2;

    uint8_t *mag_ptr = ptr;
    uint8_t *phase_ptr = ptr + (n_subcarriers * 4);
    
    ptr = phase_ptr + (n_subcarriers * 4);

    for (int i = 0; i < n_subcarriers; i++) {
        int8_t i_val = csi_data[i * 2];
        int8_t q_val = csi_data[i * 2 + 1];

        float f_i = (float)i_val;
        float f_q = (float)q_val;

        float mag = sqrtf(f_i * f_i + f_q * f_q);
        float phase = atan2f(f_q, f_i);

        memcpy(mag_ptr + (i * 4), &mag, 4);
        memcpy(phase_ptr + (i * 4), &phase, 4);
    }

    uart_write_bytes(EX_UART_NUM, (const char *)s_tx_buf, packet_size);
}


void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    const uart_config_t uart_config = {
        .baud_rate = TEST_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
    };
    ESP_ERROR_CHECK(uart_driver_install(EX_UART_NUM, TX_BUF_SIZE * 2, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(EX_UART_NUM, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(EX_UART_NUM, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));

    wifi_csi_config_t csi_config = {
        .lltf_en           = true,
        .htltf_en          = true,
        .stbc_htltf2_en    = true,
        .ltf_merge_en      = false,
        .channel_filter_en = false,
        .manu_scale        = false,
        .shift             = false,
    };
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi_config));
    
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(wifi_csi_rx_cb, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
