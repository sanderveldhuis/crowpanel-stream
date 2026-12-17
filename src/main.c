/*
 * Display client for the Elecrow CrowPanel Advance 10.1" (ESP32-P4)
 *
 * - Receives JPEG frames as binary WebSocket messages and shows them on the
 *   1024x600 MIPI-DSI panel (EK79007) using the P4 hardware JPEG decoder.
 * - Sends touch presses (GT911) back over the same WebSocket as JSON:
 *   {"type":"click","x":123,"y":456}
 * - Wi-Fi is provided by the on-board ESP32-C6 through ESP-Hosted (SDIO).
 */

void app_main(void)
{
}
