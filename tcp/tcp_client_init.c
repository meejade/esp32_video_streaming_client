/*
 * SPDX-FileCopyrightText: 2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include "nvs_flash.h"
#include "esp_netif.h"
#include "protocol_examples_common.h"
#include "esp_event.h"
#include "esp_log.h"

static const char *TAG = "TCP_INIT";

esp_err_t tcp_v4_init(void)
{
    esp_err_t ret;

    // Initialize NVS flash
    ret = nvs_flash_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize TCP/IP network interface
    ret = esp_netif_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize network interface: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create default event loop
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create event loop: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize Wi-Fi or Ethernet connection
    ret = example_connect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to connect to network: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Network initialization successful");
    return ESP_OK;
}

esp_err_t tcp_v4_reconnect(void)
{
    esp_err_t ret;

    // Disconnect from current network if any
    ret = example_disconnect();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Warning during disconnect: %s", esp_err_to_name(ret));
        // Continue anyway as we want to reconnect
    }

    // Small delay to ensure clean disconnect
    vTaskDelay(pdMS_TO_TICKS(1000));

    // Try to reconnect
    ret = example_connect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to reconnect to network: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Network reconnection successful");
    return ESP_OK;
}