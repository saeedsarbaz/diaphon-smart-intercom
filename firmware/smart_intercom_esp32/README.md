# ESP32 Firmware

Open `smart_intercom_esp32.ino` in Arduino IDE.

## Board

Target:

```text
ESP32-S3 development board
```

## First Boot

The public package uses placeholders:

```cpp
const char *DEFAULT_STA_SSID = "YOUR_WIFI_SSID";
const char *DEFAULT_STA_PASS = "CHANGE_ME_PASSWORD";
const char *DEFAULT_EVENT_WEBHOOK_URL = "https://YOUR_N8N_DOMAIN/webhook/diaphon_event";
const char *DEFAULT_EVENT_WEBHOOK_TOKEN = "CHANGE_ME_DIAPHON_TOKEN";
```

You can either edit these before flashing or boot the ESP32 and change values
from `/settings`.

Fallback AP defaults:

```text
SSID: Diaphon-Setup
PASS: CHANGE_ME_PASSWORD
```

Change the AP and admin passwords before installing.

## Useful Pages

```text
/ping          public health check
/              dashboard, admin protected
/settings      persistent settings
/diagnostics   self-test and notification tests
/update        browser OTA update
/factory-reset clears saved settings
```

Do not expose the ESP32 web UI to the public internet.

