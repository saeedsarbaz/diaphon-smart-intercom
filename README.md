# Diaphon Smart Intercom

ESP32-S3 controller, n8n workflows, self-hosted ntfy setup, wiring notes, and
enclosure files for replacing or augmenting an old analog apartment diaphone.

The goal is simple: keep the original building intercom electrically safe, add
fast phone notifications, and allow remote door-open without exposing the ESP32
to the public internet.

## Features

- Detects intercom ring through an isolated optocoupler input.
- Pulses a relay across the building door-open contacts.
- Runs a local ESP32 dashboard, settings page, diagnostics, and browser OTA.
- Sends urgent ring notifications to iPhone through self-hosted ntfy.
- Uses n8n as a safe outbound command mailbox for remote open.
- Provides a public ntfy.sh backup alert/open path if the VPS/VDS is down.
- Includes optional sensor support for reed switch, buzzer, microphone digital
  output, MPU6050 motion/tamper, and DS18B20 temperature.
- Includes 3D printable enclosure files and a module-carrier wiring plan.

## System Architecture

Normal alert path:

```text
Analog intercom ring
-> optocoupler
-> ESP32-S3
-> n8n event webhook on VPS/VDS
-> self-hosted ntfy
-> iPhone ntfy app
```

Normal remote open path:

```text
iPhone ntfy Open Door action
-> n8n open-command webhook
-> n8n stores one short-lived command
-> ESP32 polls n8n outbound
-> relay pulse
```

Backup path when VPS/VDS is down:

```text
ESP32
-> public ntfy.sh backup topic
-> iPhone ntfy backup subscription
-> Open Door Backup action
-> public ntfy.sh command topic
-> ESP32 polls backup command topic outbound
-> relay pulse
```

## Repository Layout

```text
firmware/smart_intercom_esp32/
  ESP32-S3 Arduino sketch

workflows/n8n/
  Importable n8n workflows for ntfy alerts and safe remote open

vps/ntfy/
  Docker Compose and ntfy server config for a VPS/VDS

hardware/pcb/
  Module-carrier/perfboard wiring reference and connection table

hardware/enclosure/
  OpenSCAD, STL, 3MF, and preview files for the enclosure

docs/
  Setup, wiring, n8n, iPhone, and publish checklist docs
```

## Quick Start

1. Read [docs/SAFETY.md](docs/SAFETY.md).
2. Wire the bench version from [docs/WIRING.md](docs/WIRING.md).
3. Open `firmware/smart_intercom_esp32/smart_intercom_esp32.ino` in Arduino IDE.
4. Replace placeholder defaults or set them later from the ESP32 `/settings` page.
5. Import both n8n workflows from `workflows/n8n/`.
6. Deploy ntfy on your VPS/VDS using `vps/ntfy/`.
7. Subscribe in the iPhone ntfy app.
8. Test on USB power before connecting to the real intercom.

## Important Safety Note

Use relay `COM` + `NO` for the door-open contacts. Do not use `NC`.

```text
Building open terminal A -> relay COM
Building open terminal B -> relay NO
Relay NC -> not connected
```

Measure your building intercom before connecting anything. Ring circuits can
use AC or DC and may not be safe for direct GPIO connection.

## Secrets

This public package uses placeholders such as:

```text
YOUR_N8N_DOMAIN
YOUR_NTFY_DOMAIN
CHANGE_ME_DIAPHON_TOKEN
CHANGE_ME_BACKUP_OPEN_TOKEN
```

Generate fresh values for your own deployment. Never publish your live WiFi,
admin, webhook, ntfy, VPS, or backup command credentials.

