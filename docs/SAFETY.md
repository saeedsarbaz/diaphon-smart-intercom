# Safety

This project interfaces with a building entry/intercom system. Measure first,
connect later.

## Bench First

Before touching the building intercom:

1. Upload firmware over USB.
2. Confirm the ESP32 web UI works.
3. Confirm the relay output changes only during the open pulse.
4. Confirm ring input logic using a jumper or safe low-voltage test source.
5. Confirm notifications and remote open command flow.

## Intercom Measurements

Measure and document:

| Signal | What to measure |
|---|---|
| Ring terminals | AC/DC voltage while idle and while ringing |
| Door-open terminals | Whether they are dry contacts or powered |
| Polarity | If the door circuit is DC |
| Isolation | Intercom side must not share ground with ESP32 side unless intentionally designed |

## Relay Wiring

Use fail-safe dry-contact wiring:

```text
Building open terminal A -> relay COM
Building open terminal B -> relay NO
Relay NC -> not connected
```

Avoid `NC` for door-open circuits. A power failure can create unsafe behavior.

## Ring Input

Use an optocoupler or optocoupler module. Do not connect unknown intercom ring
voltage directly to an ESP32 GPIO.

The firmware expects the ring input to be active LOW with `INPUT_PULLUP`.

