# Choosing an example

> [🇫🇷 Version française](../fr/examples.md)

The `examples/` folder provides several configuration levels. You do not need to start with the complete reference file.

| Example | Recommended use |
| --- | --- |
| `minimal-one-battery.yaml` | Validate wiring, UART and essential values with one battery. |
| `recommended-one-battery.yaml` | Normal use: important sensors plus useful optional information without excessive entity count. |
| `two-batteries-packages.yaml` | Two-battery rack using reusable packages. |
| `three-batteries-packages.yaml` | Three-battery rack using the same reusable package. |
| `pvbrain-psram.yaml` | Heavily loaded ESP32-S3 with PSRAM, especially PVBrain. |
| `full-public-entities.yaml` | Reference containing every canonical public entity key. It is not intended to be copied unchanged into every installation. |

## Recommended method

1. Start with the minimal example.
2. Confirm that `protocol_online` and `battery_online` become online.
3. Check voltage, current, SOC and temperature.
4. Move to the recommended example.
5. Enable INFO, STAT, BAT or SOH only when the corresponding data is useful.
6. Use packages as soon as several batteries need the same entity layout.

Every entity is optional. Declaring fewer entities reduces the Home Assistant entity set and the ESPHome metadata stored for them.
