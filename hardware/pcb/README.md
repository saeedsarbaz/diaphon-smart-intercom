# Module Carrier / PCB Reference

This folder contains the connection plan for a simple module-carrier board or
perfboard build. It is not a finalized manufactured PCB/Gerber release yet.

Included:

```text
module_connections.csv
diaphon_layout_preview.svg
```

Recommended board concept:

- ESP32-S3 dev board socket/header
- relay module header
- optocoupler ring input header
- terminal block for building door-open contacts
- terminal block for ring sense input
- headers for buzzer, LEDs, reed switch, MPU6050, DS18B20, microphone module
- clear separation between intercom-side wiring and ESP32 low-voltage wiring

Use relay `COM` + `NO` only for the building door-open contacts.

