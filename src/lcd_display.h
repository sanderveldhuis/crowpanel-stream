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

#include <stdint.h>

/**
 * @brief Initialize backlight, MIPI DSI panel, and LVGL layer
 * @details Aborts on failure
 */
void lcd_display_init(void);

/**
 * @brief Set the backlight brightness
 * @details Aborts on failure
 *
 * @param[in] percent 0-100 scale, 0 turns the backlight off
 */
void lcd_display_set_backlight(uint8_t percent);

/**
 * @brief Display a text string on the screen
 *
 * @param[in] text The text to display
 */
void lcd_display_show_text(const char *text);

/**
 * @brief Display a JPEG image on the screen
 *
 * @param[in] jpeg_buffer Pointer to the JPEG image buffer
 * @param[in] jpeg_size Size of the JPEG image buffer
 */
void lcd_display_show_jpeg(const uint8_t *jpeg_buffer, uint32_t jpeg_size);
