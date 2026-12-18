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

/**
 * @brief Initialize I2C master bus and touch panel I2C device
 * @details Aborts on failure
 */
void touch_panel_init(void);

/**
 * @brief Start the touch panel task to catch touch events
 * @details Aborts on failure
 */
void touch_panel_start(void);
