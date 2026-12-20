/**
 * @brief Receive display frames and sends touch coordinates over WebSocket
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
#include "esp_event_base.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/projdefs.h"
#include "lcd_display.h"
#include "websocket.h"

static void _websocket_event_handler(void *handler_args, esp_event_base_t event_base, int32_t event_id, void *event_data);

static esp_websocket_client_handle_t client_handle = NULL;
static bool started = false;

static const char *TAG = "WEBSOCKET";

void websocket_init(void)
{
    lcd_display_show_text("Initializing WebSocket");

    // Initialize WebSocket
    esp_websocket_client_config_t client_config = {
        .uri = CONFIG_CROWPANEL_WEBSOCKET_URI,
        .buffer_size = 32768,
        .task_stack = 6144,
        .reconnect_timeout_ms = 3000,
        .network_timeout_ms = 10000,
    };
    client_handle = esp_websocket_client_init(&client_config);
    ESP_ERROR_CHECK(client_handle != NULL ? ESP_OK : ESP_FAIL);

    // Register event handlers
    ESP_ERROR_CHECK(esp_websocket_register_events(client_handle, WEBSOCKET_EVENT_ANY, _websocket_event_handler, NULL));

    ESP_LOGI(TAG, "WebSocket initialized");
}

void websocket_start(void)
{
    if (started)
    {
        return;
    }

    // Only start when not yet started
    lcd_display_show_text("Starting WebSocket");
    ESP_ERROR_CHECK(esp_websocket_client_start(client_handle));
    started = true;

    ESP_LOGI(TAG, "WebSocket started");
}

void websocket_stop(void)
{
    if (!started)
    {
        return;
    }

    // Only stop when not yet stopped
    ESP_ERROR_CHECK(esp_websocket_client_stop(client_handle));
    started = false;

    ESP_LOGI(TAG, "WebSocket stopped");
}

void websocket_send(const char *message, int length)
{
    static uint8_t fail_count = 0;
    if (started && client_handle != NULL && esp_websocket_client_is_connected(client_handle))
    {
        int result = esp_websocket_client_send_text(client_handle, message, length, pdMS_TO_TICKS(500));
        ESP_LOGI(TAG, "WebSocket sent message: %s len: %d result: %d", message, length, result);

        // TODO: Workaround for occasional send failures, to be analysed further
        if (result < 0)
        {
            fail_count++;
            ESP_ERROR_CHECK(fail_count < 5 ? ESP_OK : ESP_FAIL);
        }
        else
        {
            fail_count = 0;
        }
    }
}

static void _websocket_event_handler(void *handler_args, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    static int retry_count = 0;
    static char buf[64];
    (void)handler_args;
    (void)event_base;

    switch (event_id)
    {
    case WEBSOCKET_EVENT_CONNECTED:
    {
        ESP_LOGI(TAG, "WebSocket connected");
        lcd_display_show_text("WebSocket connected");
        retry_count = 0;
        break;
    }
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_DISCONNECTED:
    {
        ESP_LOGI(TAG, "Connecting WebSocket (%d)", retry_count);
        snprintf(buf, 64, "Connecting WebSocket (%d)", retry_count);
        lcd_display_show_text(buf);
        retry_count++;
        break;
    }
    case WEBSOCKET_EVENT_DATA:
    {
        // esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;
        // TODO: implement handling of WebSocket data
        break;
    }
    break;
        // Ignoring other events
    }
}
