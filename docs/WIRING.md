# Wiring

Default ESP32-S3 GPIO plan:

| Function | GPIO | Direction | Notes |
|---|---:|---|---|
| Ring optocoupler output | 4 | input | Active LOW, `INPUT_PULLUP` |
| Relay module input | 5 | output | Default firmware assumes active LOW relay module |
| Passive buzzer | 6 | output | Short chime on ring/test |
| Door reed switch | 7 | input | Active LOW, optional |
| MPU6050 SDA | 9 | I2C | Optional motion/tamper sensor |
| MPU6050 SCL | 10 | I2C | Optional motion/tamper sensor |
| WiFi LED | 11 | output | ON when STA WiFi connected |
| Ring LED | 12 | output | Holds after ring |
| Sound sensor DO | 13 | input | Optional, active LOW |
| DS18B20 data | 14 | one-wire | Optional temperature sensor |

## Module Connections

Power:

```text
ESP32 5V/VBUS -> relay module VCC, if using 5V relay module
ESP32 3V3     -> MPU6050 VCC, reed module VCC, sound module VCC as required
ESP32 GND     -> low-voltage module grounds
```

Ring detection:

```text
Intercom ring terminals -> resistor network -> optocoupler input side
Optocoupler output collector/open output -> ESP32 GPIO 4
Optocoupler output ground -> ESP32 GND
```

Door open:

```text
ESP32 GPIO 5 -> relay module IN
Relay COM    -> building open terminal A
Relay NO     -> building open terminal B
Relay NC     -> not connected
```

I2C:

```text
ESP32 GPIO 9  -> MPU6050 SDA
ESP32 GPIO 10 -> MPU6050 SCL
ESP32 3V3     -> MPU6050 VCC
ESP32 GND     -> MPU6050 GND
```

## Relay Polarity

The default firmware setting is:

```cpp
constexpr bool RELAY_ACTIVE_HIGH = false;
```

Change it only if your relay module turns on with a HIGH signal.

