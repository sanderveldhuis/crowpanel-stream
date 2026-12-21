/**
 * @brief Setup Wi-Fi connection and handle disconnected events to initiate a reconnect
 * @details Elecrow CrowPanel Advance 10.1" (ESP32-P4) hardware version 1.2 and 1.3
 *
 * @copyright
 * (c) 2027 Sander Veldhuis, All rights reserved.
 *
 * NOTICE:
 *
 * All the information and materials contained herein, including the
 * intellectual and technical concepts, are the property of Sander Veldhuis
 * and may be covered by patents, patents in process, and are protected by
 * trade secret and/or copyright law.
 *
 * The copyright notice above does not evidence any actual or intended
 * publication or disclosure of this source code, which includes information
 * and materials that are confidential and/or proprietary and trade secrets of
 * Sander Veldhuis.
 *
 * Any reproduction, dissemination, modification, distribution, public
 * performance, public display of or any other use of this source code and/or
 * any other information and/or material contained herein without the prior
 * written consent of Sander Veldhuis is strictly prohibited and in violation
 * of applicable laws.
 *
 * The receipt or possession of this source code and/or related information
 * does not convey or imply any rights to reproduce, disclose or distribute
 * its contents or to manufacture, use or sell anything that it may describe
 * in whole or in part.
 */

#include <stdint.h>
#include <stdio.h>
#include "esp_err.h"
#include "esp_event.h"
#include "esp_event_base.h"
#include "esp_hosted.h"
#include "esp_hosted_transport_config.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_ip_addr.h"
#include "esp_netif_types.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "esp_wifi_types_generic.h"
#include "lcd_display.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "soc/gpio_num.h"
#include "websocket.h"
#include "wifi.h"

static void _wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data);

static const char *TAG = "WIFI";

void wifi_init(void)
{
    lcd_display_show_text("Initializing Wi-Fi");

    // Initialize Non-Volatile Storage for Wi-Fi configuration
    esp_err_t result = nvs_flash_init();
    if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(result);

    // Setup network interface for Wi-Fi
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    // Workaround: PlatformIO's linker drops the default settings so we overwrite it here
    struct esp_hosted_sdio_config hosted_config = INIT_DEFAULT_HOST_SDIO_CONFIG();
    hosted_config.pin_d0.pin = GPIO_NUM_17;    // Instead of default 14
    hosted_config.pin_d1.pin = GPIO_NUM_16;    // Instead of default 15
    hosted_config.pin_d2.pin = GPIO_NUM_15;    // Instead of default 16
    hosted_config.pin_d3.pin = GPIO_NUM_14;    // Instead of default 17
    hosted_config.pin_reset.pin = GPIO_NUM_32; // Instead of default 54
    ESP_ERROR_CHECK(esp_hosted_sdio_set_config(&hosted_config) == ESP_TRANSPORT_OK ? ESP_OK : ESP_FAIL);
    ESP_ERROR_CHECK(esp_hosted_init());
    ESP_ERROR_CHECK(esp_hosted_connect_to_slave());

    // Initialize Wi-Fi
    wifi_init_config_t wifi_init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_config));

    // Register event handlers
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &_wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &_wifi_event_handler, NULL, NULL));

    // Initialize station interface for Wi-Fi
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = CONFIG_CROWPANEL_WIFI_SSID,
            .password = CONFIG_CROWPANEL_WIFI_PASSWORD,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE)); // Lowest latency for streaming

    ESP_LOGI(TAG, "Wi-Fi initialized");
}

static void _wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    static uint32_t retry_count = 0;
    static char buffer[30];

    // Unused parameters
    (void)arg;

    // Handle events
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START)
    {
        snprintf(buffer, 30, "Connecting Wi-Fi (%d)", retry_count);
        ESP_LOGI(TAG, "%s", buffer);
        lcd_display_show_text(buffer);
        esp_wifi_connect();
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED)
    {
        // Stop the WebSocket connection once Wi-Fi is disconnected
        websocket_stop();

        snprintf(buffer, 30, "Connecting Wi-Fi (%d)", retry_count);
        ESP_LOGI(TAG, "%s", buffer);
        lcd_display_show_text(buffer);
        esp_wifi_connect();
        retry_count++;
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP)
    {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Wi-Fi connected, IP " IPSTR, IP2STR(&event->ip_info.ip));
        retry_count = 0;

        // Start the WebSocket connection once Wi-Fi is connected
        websocket_start();
    }
}
