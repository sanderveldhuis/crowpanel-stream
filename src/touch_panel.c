/**
 * @brief Catches touch events and sends them as JSON messages over the WebSocket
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
#include <stdint.h>
#include <stdio.h>
#include "driver/i2c_master.h"
#include "driver/i2c_types.h"
#include "esp_err.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_lcd_types.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/projdefs.h"
#include "freertos/task.h"
#include "hal/i2c_types.h"
#include "soc/clk_tree_defs.h"
#include "soc/gpio_num.h"
#include "touch_panel.h"
#include "websocket.h"

static void _touch_panel_task(void *arg);

static esp_lcd_panel_io_handle_t tp_io_handle = NULL;
static esp_lcd_touch_handle_t tp_handle = NULL;

static const char *TAG = "TOUCH_PANEL";

void touch_panel_init(void)
{
    // Initialize I2C master bus
    i2c_master_bus_handle_t i2c_bus_handle = NULL;
    i2c_master_bus_config_t i2c_bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = GPIO_NUM_45,
        .scl_io_num = GPIO_NUM_46,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_config, &i2c_bus_handle));

    // Construct I2C device configuration
    esp_lcd_panel_io_i2c_config_t i2c_dev_config = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    i2c_dev_config.scl_speed_hz = 400000; // 400 kHz I2C clock speed

    // GT911 bounds and reset/interrupt levels
    esp_lcd_touch_config_t tp_config = {
        .x_max = 1024, // Horizontal resolution
        .y_max = 600,  // Vertical resolution
        .rst_gpio_num = GPIO_NUM_40,
        .int_gpio_num = GPIO_NUM_42,
        .levels = {
            .reset = 0,
            .interrupt = 0,
        },
        .flags = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
    };
    tp_config.driver_data = (void *)&i2c_dev_config.dev_addr;

    // Create the touch panel on the I2C bus
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(i2c_bus_handle, &i2c_dev_config, &tp_io_handle));
    if (esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_config, &tp_handle) != ESP_OK)
    {
        // Touch panel may power up on its backup address; retry with it
        ESP_LOGI(TAG, "Touch panel not found at primary address, retrying with backup address");
        i2c_dev_config.dev_addr = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(i2c_bus_handle, &i2c_dev_config, &tp_io_handle));
        ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_gt911(tp_io_handle, &tp_config, &tp_handle));
    }

    ESP_LOGI(TAG, "Touch panel initialized");
}

void touch_panel_start(void)
{
    xTaskCreate(_touch_panel_task, "touch_panel_task", 4096, NULL, 5, NULL);
    ESP_LOGI(TAG, "Touch panel started");
}

static void _touch_panel_task(void *arg)
{
    esp_lcd_touch_point_data_t point = {0};
    uint8_t point_count = 0;
    bool was_pressed = false;
    char message[34];

    // Unused parameters
    (void)arg;

    while (1)
    {
        // Trigger a read of the GT911 registers
        if (esp_lcd_touch_read_data(tp_handle) == ESP_OK)
        {
            // Give the driver a moment to finish copying the data
            vTaskDelay(pdMS_TO_TICKS(10));

            // Get the touch data from the driver
            if (esp_lcd_touch_get_data(tp_handle, &point, &point_count, 1) == ESP_OK)
            {
                // Detect new press events
                bool pressed = point_count > 0;
                if (pressed && !was_pressed)
                {
                    // Clamp the touch coordinates to the panel resolution
                    uint16_t x = point.x < 1024 ? point.x : 1023;
                    uint16_t y = point.y < 600 ? point.y : 599;

                    // Send the click event
                    int length = snprintf(message, 34, "{\"type\":\"click\",\"x\":%u,\"y\":%u}", x, y);
                    websocket_send(message, length);
                }
                was_pressed = pressed;
            }
        }

        // Delay to prevent task watchdog trigger and allow other tasks to run
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
