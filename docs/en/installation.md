# Installation

> [🇫🇷 Version française](../fr/installation.md)


This page explains how to install the Pylontech ESPHome external component and connect it to a Pylontech console port.

## 1. Add the external component

Add the repository to your ESPHome YAML:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]
```

For local testing, you can also use a local source path. The public examples use the Git source because it is the simplest installation method for most users.

## 2. Configure UART

The component communicates through the Pylontech console UART protocol. A typical ESPHome UART block looks like this:

```yaml
uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  rx_buffer_size: 4096
```

The exact pins depend on your ESP board and wiring.

The Pylontech console port is not a simple direct GPIO connection. In typical installations you need an RS232-to-TTL adapter between the battery console port and the ESP UART pins. A MAX3232-based adapter is commonly used.

## 3. Declare the parent component

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

The parent component owns the UART protocol, command scheduler, receive buffers and global state. It does not create Home Assistant entities by itself. Entities are declared under `sensor:`, `text_sensor:`, `binary_sensor:`, `button:` and `switch:`.

## 4. Add entities

Example system sensors:

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_voltage:
      name: "Pylontech System Voltage"
    system_current:
      name: "Pylontech System Current"
    system_soc:
      name: "Pylontech System SOC"
```

Example battery sensors:

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Battery 1 Voltage"
    current:
      name: "Pylontech Battery 1 Current"
    soc:
      name: "Pylontech Battery 1 SOC"
```

## 5. Recommended first flash

For a first flash, keep the configuration simple. Enable only a few sensors and one battery. Once communication is stable, add more entities or use the package examples.

A good first test is:

- `protocol_online`
- `system_voltage`
- `system_current`
- `system_soc`
- one battery with `voltage`, `current`, `soc`, `temperature`

## 6. ESP32-S3 and PSRAM

For large installations, enable PSRAM in ESPHome and use a PSRAM memory mode:

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram
```

Use `psram_aggressive` only when you intentionally want stronger upfront reservation of component-managed buffers.
