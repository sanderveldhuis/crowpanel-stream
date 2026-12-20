/**
 * @brief Initialize and control the backlight and MIPI DSI panel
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

#include <stddef.h>
#include "driver/gpio.h"
#include "driver/jpeg_decode.h"
#include "driver/jpeg_types.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_lcd_ek79007.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_dev.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_types.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "hal/gpio_types.h"
#include "hal/ledc_types.h"
#include "lcd_display.h"
#include "lvgl.h"
#include "soc/clk_tree_defs.h"

#define LCD_DISPLAY_BACKLIGHT_PIN 31             // LCD display backlight pin
#define JPEG_DECODE_BUFFER_SIZE (1024 * 608 * 2) // 1024x600 rounded up to a 16-line MCU (YUV420) with 2 bytes per pixel

static const char *TAG = "LCD_DISPLAY";

static esp_ldo_channel_handle_t ldo_3_handle = NULL;
static esp_ldo_channel_handle_t ldo_4_handle = NULL;
static esp_lcd_dsi_bus_handle_t dsi_handle = NULL;
static esp_lcd_panel_io_handle_t dbi_handle = NULL;
static esp_lcd_panel_handle_t panel_handle = NULL;
static lv_display_t *lvgl_display = NULL;
static jpeg_decoder_handle_t decoder_handle = NULL;
static uint8_t *decoder_buffer = NULL;
static lv_obj_t *label = NULL;
static lv_obj_t *image = NULL;

void lcd_display_init(void)
{
    // MIPI D-PHY is powered by internal LDO channel 3
    esp_ldo_channel_config_t ldo_3_config = {
        .chan_id = 3,
        .voltage_mv = 2500,
    };
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&ldo_3_config, &ldo_3_handle));

    // Panel analogue is powered by internal LDO channel 4
    esp_ldo_channel_config_t ldo_4_config = {
        .chan_id = 4,
        .voltage_mv = 3300,
    };
    ESP_ERROR_CHECK(esp_ldo_acquire_channel(&ldo_4_config, &ldo_4_handle));

    // Backlight initialization
    gpio_config_t gpio_cofig = {
        .pin_bit_mask = (1ULL << LCD_DISPLAY_BACKLIGHT_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = false,
        .pull_down_en = false,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpio_cofig));
    ledc_timer_config_t timer_config = {
        .clk_cfg = LEDC_USE_PLL_DIV_CLK,
        .duty_resolution = LEDC_TIMER_11_BIT,
        .freq_hz = 30000,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));
    ledc_channel_config_t channel_config = {
        .gpio_num = LCD_DISPLAY_BACKLIGHT_PIN,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    // Construct MIPI DSI bus for MIPI DSI panel
    esp_lcd_dsi_bus_config_t dsi_config = EK79007_PANEL_BUS_DSI_2CH_CONFIG();
    dsi_config.phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT;
    ESP_ERROR_CHECK(esp_lcd_new_dsi_bus(&dsi_config, &dsi_handle));

    // Construct DBI I/O for sending commands to MIPI DSI panel
    esp_lcd_dbi_io_config_t dbi_config = EK79007_PANEL_IO_DBI_CONFIG();
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_dbi(dsi_handle, &dbi_config, &dbi_handle));

    // DPI video timing
    // TODO: change to LCD_COLOR_PIXEL_FORMAT_RGB888 (24 bits) for JPEG?
    esp_lcd_dpi_panel_config_t dpi_config = EK79007_1024_600_PANEL_60HZ_CONFIG(LCD_COLOR_PIXEL_FORMAT_RGB565);
    dpi_config.dpi_clock_freq_mhz = 51;
    dpi_config.video_timing.hsync_pulse_width = 70;
    dpi_config.video_timing.vsync_pulse_width = 10;

    // Vendor config ties the DSI bus and DPI timing together
    ek79007_vendor_config_t vendor_config = {
        .mipi_config = {
            .dsi_bus = dsi_handle,
            .dpi_config = &dpi_config,
        },
    };
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_config,
    };

    // Create, reset, and init the MIPI DSI panel
    ESP_ERROR_CHECK(esp_lcd_new_panel_ek79007(dbi_handle, &panel_config, &panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_handle));

    // Initialize LVGL layer
    lvgl_port_cfg_t lvgl_config = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_config.task_priority = 1;
    lvgl_config.task_stack = 8192 * 2;
    lvgl_config.task_max_sleep_ms = 10;
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_config));
    lvgl_port_display_cfg_t display_config = {
        .io_handle = dbi_handle,
        .panel_handle = panel_handle,
        .control_handle = panel_handle,
        .buffer_size = (1024 * 600 * ((16 + 7) / 8)), // TODO: change 16 bits to 24 bits for JPEG?
        .double_buffer = true,
        .hres = 1024,
        .vres = 600,
        .monochrome = false,
        .color_format = LV_COLOR_FORMAT_RGB565, // TODO: change 16 bits to 24 bits for JPEG?
        .rotation = {
            .swap_xy = false,
            .mirror_x = false,
            .mirror_y = false,
        },
        .flags = {
            .buff_dma = false,
            .buff_spiram = true,
            .sw_rotate = true,
            .swap_bytes = true,
            .full_refresh = false,
            .direct_mode = false,
        },
    };
    lvgl_port_display_dsi_cfg_t lvgl_dsi_config = {
        .flags = {
            .avoid_tearing = false,
        },
    };
    lvgl_display = lvgl_port_add_disp_dsi(&display_config, &lvgl_dsi_config);
    ESP_ERROR_CHECK(lvgl_display != NULL ? ESP_OK : ESP_FAIL);

    // Acquire the LVGL lock before touching any LVGL object
    ESP_ERROR_CHECK(lvgl_port_lock(0) ? ESP_OK : ESP_FAIL);

    // Set background and opacity
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_make(0x00, 0x00, 0x00), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);

    // Release the lock so the LVGL task can render the background
    lvgl_port_unlock();

    // Enable backlight, only after MIPI DSI panel is initialized
    lcd_display_set_backlight(100);

    // Initialize JPEG decoder
    jpeg_decode_engine_cfg_t decoder_config = {
        .intr_priority = 0,
        .timeout_ms = 50,
    };
    ESP_ERROR_CHECK(jpeg_new_decoder_engine(&decoder_config, &decoder_handle));

    // Allocate 16-byte aligned PSRAM buffer for RGB565 output
    jpeg_decode_memory_alloc_cfg_t memory_config = {
        .buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER,
    };
    size_t allocated = 0;
    decoder_buffer = (uint8_t *)jpeg_alloc_decoder_mem(JPEG_DECODE_BUFFER_SIZE, &memory_config, &allocated);
    ESP_ERROR_CHECK(decoder_buffer != NULL ? ESP_OK : ESP_FAIL);

    ESP_LOGI(TAG, "LCD display initialized");
}

void lcd_display_set_backlight(uint8_t percent)
{
    // Linear mapping with a floor so low values still light up
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, percent > 0 ? ((percent * 18) + 200) : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    ESP_LOGI(TAG, "LCD display backlight set to %d%%", percent);
}

void lcd_display_show_text(const char *text)
{
    // Acquire the LVGL lock before touching any LVGL object
    ESP_ERROR_CHECK(lvgl_port_lock(0) ? ESP_OK : ESP_FAIL);

    // Construct the label and delete old objects if it exists
    lv_obj_t *screen = lv_screen_active();
    if (label != NULL)
    {
        lv_obj_delete(label);
    }
    if (image != NULL)
    {
        lv_obj_delete(image);
    }
    label = lv_label_create(screen);
    ESP_ERROR_CHECK(label != NULL ? ESP_OK : ESP_FAIL);
    lv_label_set_text(label, text);

    // Construct style
    static lv_style_t label_style;
    lv_style_init(&label_style);
    lv_style_set_text_font(&label_style, &lv_font_montserrat_14);
    lv_style_set_text_color(&label_style, lv_color_make(0xFF, 0xFF, 0xFF));
    lv_style_set_bg_opa(&label_style, LV_OPA_TRANSP);
    lv_obj_add_style(label, &label_style, LV_PART_MAIN);

    // Center the label on the screen
    lv_obj_center(label);

    // Release the lock so the LVGL task can render the frame
    lvgl_port_unlock();
}

void lcd_display_show_jpeg(const uint8_t *jpeg_buffer, uint32_t jpeg_size)
{
    // Get image dimensions from the JPEG header automatically
    jpeg_decode_picture_info_t jpeg_info;
    ESP_ERROR_CHECK(jpeg_decoder_get_info(jpeg_buffer, jpeg_size, &jpeg_info));

    // Decode into rgb_buf using hardware
    jpeg_decode_cfg_t decode_config = {
        .output_format = JPEG_DECODE_OUT_FORMAT_RGB565,
        .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_RGB,
    };
    uint32_t data_size = 0;
    ESP_ERROR_CHECK(jpeg_decoder_process(decoder_handle, &decode_config, jpeg_buffer, jpeg_size, decoder_buffer, JPEG_DECODE_BUFFER_SIZE, &data_size));

    // Acquire the LVGL lock before touching any LVGL object
    ESP_ERROR_CHECK(lvgl_port_lock(0) ? ESP_OK : ESP_FAIL);

    // Construct the image and delete old objects if it exists
    lv_obj_t *screen = lv_screen_active();
    if (label != NULL)
    {
        lv_obj_delete(label);
    }
    if (image != NULL)
    {
        lv_obj_delete(image);
    }
    image = lv_image_create(screen);
    ESP_ERROR_CHECK(image != NULL ? ESP_OK : ESP_FAIL);

    // Construct image descriptor
    static lv_image_dsc_t jpeg_descriptor;
    memset(&jpeg_descriptor, 0, sizeof(lv_image_dsc_t));
    jpeg_descriptor.header.magic = LV_IMAGE_HEADER_MAGIC;
    jpeg_descriptor.header.cf = LV_COLOR_FORMAT_RGB565;
    jpeg_descriptor.header.w = jpeg_info.width;
    jpeg_descriptor.header.h = jpeg_info.height;
    jpeg_descriptor.header.stride = jpeg_info.width * 2;
    jpeg_descriptor.data_size = data_size;
    jpeg_descriptor.data = decoder_buffer;
    lv_image_set_src(image, &jpeg_descriptor);

    // Force redraw even if the image pointer didn't change
    lv_obj_invalidate(image);

    // Center the image on the screen
    lv_obj_center(image);

    // Release the lock so the LVGL task can render the frame
    lvgl_port_unlock();
}
