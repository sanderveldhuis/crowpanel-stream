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

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "esp_cache.h"
#include "esp_err.h"
#include "esp_event_base.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/projdefs.h"
#include "json_parser.h"
#include "lcd_display.h"
#include "sdkconfig.h"
#include "websocket.h"

#define MAX_JPEG_SIZE (512 * 1024)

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
        .enable_close_reconnect = true,
    };
    client_handle = esp_websocket_client_init(&client_config);
    ESP_ERROR_CHECK(client_handle != NULL ? ESP_OK : ESP_FAIL);

    // Register event handlers
    ESP_ERROR_CHECK(esp_websocket_register_events(client_handle, WEBSOCKET_EVENT_ANY, _websocket_event_handler, NULL));

    ESP_LOGI(TAG, "WebSocket initialized");
}

void websocket_start(void)
{
    if (!started)
    {
        // Only start when not yet started
        lcd_display_show_text("Starting WebSocket");
        ESP_ERROR_CHECK(esp_websocket_client_start(client_handle));
        started = true;

        ESP_LOGI(TAG, "WebSocket started");
    }
}

void websocket_stop(void)
{
    // Only stop when not yet stopped
    if (started)
    {
        ESP_ERROR_CHECK(esp_websocket_client_stop(client_handle));
        started = false;

        ESP_LOGI(TAG, "WebSocket stopped");
    }
}

void websocket_send(const char *message, int length)
{
    static uint8_t fail_count = 0;

    // Only send when WebSocket is started and connected
    if (started && client_handle != NULL && esp_websocket_client_is_connected(client_handle))
    {
        int result = esp_websocket_client_send_text(client_handle, message, length, pdMS_TO_TICKS(500));
        ESP_LOGI(TAG, "WebSocket sent message: %s len: %d result: %d", message, length, result);

        // Workaround for occasional send failures probably encountered when the power supply is not sufficient
        // causing timing issues with the external ESP32C6 module. This will retry sending up to 5 times before
        // aborting, after the reboot the system will most likely work correctly.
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
    // Connection variables
    static int retry_count = 0;
    static char buffer[34];
    // Reception variables
    static bool rx_active = false;
    static size_t rx_length = 0;
    static uint8_t *rx_buffer = NULL;
    static uint32_t rx_buffer_offset = 0;

    // Unused parameters
    (void)handler_args;
    (void)event_base;

    // Initially allocate the receive buffer if not already allocated
    if (rx_buffer == NULL)
    {
        // Two receive buffers because we may need to switch buffers when one is full
        rx_buffer = (uint8_t *)heap_caps_malloc(MAX_JPEG_SIZE * 2, MALLOC_CAP_SPIRAM);
        ESP_ERROR_CHECK(rx_buffer != NULL ? ESP_OK : ESP_FAIL);
    }

    // Handle the event
    switch (event_id)
    {
    case WEBSOCKET_EVENT_CONNECTED:
    {
        ESP_LOGI(TAG, "WebSocket connected");
        lcd_display_show_text("Waiting for configuration");
        retry_count = 0;
        break;
    }
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_DISCONNECTED:
    {
        snprintf(buffer, 34, "Connecting WebSocket (%d)", retry_count);
        ESP_LOGI(TAG, "%s", buffer);
        lcd_display_show_text(buffer);
        retry_count++;
        break;
    }
    case WEBSOCKET_EVENT_DATA:
    {
        esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;

        // Only handle binary frames and continuation frames
        if (data->op_code != 0x02 && !(data->op_code == 0x00 && rx_active))
        {
            break;
        }
        // Start of a new message reception
        if (data->op_code == 0x02 && data->payload_offset == 0)
        {
            rx_active = true;
            rx_length = 0;
        }

        // Check for active reception
        if (!rx_active)
        {
            break;
        }
        // Check for buffer overflow
        if ((rx_length + data->data_len) > MAX_JPEG_SIZE)
        {
            ESP_LOGE(TAG, "Frame %d bytes larger than buffer", ((rx_length + data->data_len) - MAX_JPEG_SIZE));
            rx_active = false;
            break;
        }

        // Copy message into the reception buffer
        memcpy(&rx_buffer[rx_buffer_offset + rx_length], data->data_ptr, data->data_len);
        rx_length += data->data_len;

        // Handle complete message
        if (data->fin && (data->payload_offset + data->data_len >= data->payload_len))
        {
            rx_active = false;

            // Check if the message is a JPEG frame based on the SOI marker
            if (rx_buffer[rx_buffer_offset] == 0xFF && rx_buffer[rx_buffer_offset + 1] == 0xD8)
            {
                // Write the frame back to PSRAM from this core: the JPEG decoder reads it by DMA, and
                // dirty lines in this core's cache are not flushed by the render task on the other core.
                esp_cache_msync(&rx_buffer[rx_buffer_offset], rx_length, ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
                uint32_t jpeg_offset = rx_buffer_offset;
                rx_buffer_offset = rx_buffer_offset == 0 ? MAX_JPEG_SIZE : 0;
                lcd_display_show_jpeg(&rx_buffer[jpeg_offset], rx_length);
            }
            // '{' character assuming to be a JSON message
            else if (rx_buffer[rx_buffer_offset] == 0x7B)
            {
                // Parse the JSON message
                jparse_ctx_t json_context;
                if (json_parse_start(&json_context, &rx_buffer[rx_buffer_offset], rx_length) != OS_SUCCESS)
                {
                    ESP_LOGE(TAG, "Message not valid JSON format");
                    break;
                }
                // Get the message type
                char type[16] = {0};
                if (json_obj_get_string(&json_context, "type", type, sizeof(type)) != OS_SUCCESS)
                {
                    ESP_LOGE(TAG, "Message not valid type field");
                    json_parse_end(&json_context);
                    break;
                }

                // Handle configuration message
                if (strcmp(type, "config") == 0)
                {
                    // Get the configuration parameters
                    int brightness = 0;
                    if (json_obj_get_int(&json_context, "brightness", &brightness) == OS_SUCCESS)
                    {
                        ESP_LOGI(TAG, "Received configuration with brightness %d%%", brightness);

                        // Send acknowledgment message
                        int length = snprintf(buffer, 34, "{\"type\":\"%s\",\"ack\":1}", type);
                        websocket_send(buffer, length);

                        // Update display
                        lcd_display_set_backlight(brightness);
                    }
                    else
                    {
                        ESP_LOGE(TAG, "Message type %s not valid brightness field", type);
                    }
                }
                else
                {
                    ESP_LOGE(TAG, "Message type %s unknown", type);
                }

                // Cleanup
                json_parse_end(&json_context);
            }
            else
            {
                ESP_LOGE(TAG, "Message %d unknown", rx_buffer[rx_buffer_offset]);
            }
        }
        break;
    }
    break;
        // Ignoring other events
    }
}
