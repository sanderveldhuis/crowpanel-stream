
# CrowPanel Stream

WebSocket stream to show received JPEG frames and sending touch events for the CrowPanel Advance 10.1“ HMI ESP32-P4 IPS Touch Screen hardware version 1.2 and 1.3.

 - Receives JPEG frames as binary WebSocket messages and shows them on the 1024x600 MIPI-DSI panel (EK79007) using the P4 hardware JPEG decoder.
 - Sends touch presses (GT911) back over the same WebSocket as JSON `{"type":"click","x":123,"y":456}`
 - Wi-Fi is provided by the on-board ESP32-C6 through ESP-Hosted (SDIO).

---

## Configure

Open the project configuration menu.

```shell
pio run -t menuconfig
```

In the `CrowPanel Stream config` menu:

  * Set `Wi-Fi SSID`
  * Set `Wi-Fi Password`
  * Set `WebSocket server URI`

---

## Build and Upload

Build and upload.

```shell
# Build project
pio run
# Build and upload project
pio run -t upload
# Build, upload, and monitor project
pio run -t upload -t monitor
```
