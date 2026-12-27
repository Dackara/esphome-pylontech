# ESPHome Pylontech Component

[🇫🇷 **Documentation Française**](README-FR.md)

ESPHome external component for monitoring Pylontech battery racks through the battery **console UART port**. It exposes system, battery and cell data as native ESPHome entities that can be used directly in Home Assistant.

---

# Community & Support

📺 **YouTube:** [https://youtube.com/@DackaraDemo](https://youtube.com/@DackaraDemo)  
💬 **Discord:** [https://discord.gg/Dackara_No_Kotae](https://discord.dackara.com)  
☕ **Buy Me a Coffee:** [https://github.com/sponsors/Dackara](https://github.com/sponsors/Dackara)

---

# Project status

**Current version:** `v1.1.0`

The current version has been tested continuously for almost two weeks on the same ESP32-S3 as **PVBrain**, inside an ESPHome configuration containing nearly **2000 entities**. This demanding real-world setup confirms that the component, including its optional PSRAM-oriented memory modes, can operate reliably in a very large ESPHome project.

---

# Table of contents

- [What this project is for](#what-this-project-is-for)
- [Main features](#main-features)
- [How the component works](#how-the-component-works)
- [Hardware and console connection](#hardware-and-console-connection)
- [Installation](#installation)
- [Minimal configuration](#minimal-configuration)
- [Parent configuration options](#parent-configuration-options)
- [Choosing which command families to enable](#choosing-which-command-families-to-enable)
- [Manual commands and recovery options](#manual-commands-and-recovery-options)
- [System and per-battery entities](#system-and-per-battery-entities)
- [Multiple batteries](#multiple-batteries)
- [Estimated energy and remaining time](#estimated-energy-and-remaining-time)
- [Memory modes and PVBrain](#memory-modes-and-pvbrain)
- [Packages and examples](#packages-and-examples)
- [Documentation](#documentation)
- [Troubleshooting checklist](#troubleshooting-checklist)
- [Acknowledgements](#acknowledgements)

---

# What this project is for

This component communicates directly with Pylontech batteries through their console protocol and converts the returned data into normal ESPHome entities.

It is intended for users who want to:

- monitor a Pylontech rack without an MQTT bridge or an external polling service;
- keep all communication and parsing inside ESPHome;
- expose only the entities they actually need;
- monitor both rack-level data and individual batteries;
- retrieve cell voltages, temperatures, state information and historical counters when supported;
- use the same component on a small dedicated ESP or on a very large ESP32-S3 project;
- reduce internal RAM pressure by placing large component-managed buffers in PSRAM.

The component is not limited to a single fixed dashboard. Every entity is optional. A minimal installation may expose only voltage, current and SOC, while a maintenance-oriented installation may additionally expose cells, firmware information, event states and STAT counters.

---

# Main features

- Native ESPHome external component.
- UART console communication at the protocol level used by Pylontech batteries.
- `master` and `slave` operating roles.
- One shared communication component with separate entities for each battery address.
- Fast operating data through `pwrsys`, `pwr` and optional `getpwr`.
- Slower optional data through `info`, `stat`, `bat` and `soh`.
- System voltage, current, SOC, SOH, remaining capacity and full charge capacity.
- Individual battery voltage, current, SOC, temperature and capacity data.
- Per-cell voltages, temperatures and state lists where available.
- Derived power, remaining energy, missing energy and missing capacity.
- Estimated charge and discharge time.
- Per-battery cell voltage minimum, maximum, delta and cell indexes.
- Rack-wide cell voltage and temperature extrema with battery and cell indexes.
- Pack-to-pack voltage, current, SOC and temperature comparisons.
- Optional publication only when values change.
- Configurable command spacing and receive staging buffer.
- Optional PSRAM-aware allocation modes, including a mode intended for very large PVBrain-style installations.
- Manual command buttons and normal user-facing protocol status entities.
- Reusable package examples for one, two, three or more batteries.

---

# How the component works

The component separates frequent operating data from heavier information that does not need to be requested every few seconds.

## Fast loop

The fast loop uses the ESPHome `update_interval`, which defaults to `5s`.

| Command | Role |
| --- | --- |
| `pwrsys` | Retrieves rack/system information from the master console. |
| `pwr` | Retrieves the regular power data used for each battery. |
| `getpwr` | Retrieves more detailed power and cell information when `enable_getpwr` is enabled. |

These values are the most appropriate for dashboards and automations.

## Slow loop

The slow loop uses `slow_interval`, which defaults to `300s`.

| Command | YAML option | Purpose |
| --- | --- | --- |
| `info` | `enable_info` | Identity, board, firmware, barcode and descriptive information. |
| `stat` | `enable_stat` | Long-term counters and historical statistics. |
| `bat` | `enable_bat` | Detailed battery and per-cell state information. |
| `soh` | `enable_soh` | SOH-related per-cell information. |

These commands are optional because they generate longer responses and usually do not need real-time polling.

The first automatic `info` sequence is not sent blindly at boot. Even with `info_startup_delay: 0s`, it is scheduled only after the component has received and validated its first fast response.

---

# Hardware and console connection

The component uses the **console port** of the Pylontech battery. It does not replace or intercept the CAN or RS485 link used by an inverter.

The battery console is normally RS232-level, not direct 3.3 V TTL. A suitable RS232-to-TTL transceiver such as a MAX3232-based module is generally required between the Pylontech console and the ESP.

Important points:

- verify the pinout for the exact battery model before wiring;
- connect TX to RX and RX to TX through the correct transceiver;
- share ground between the transceiver and the ESP side as required by the interface;
- never connect RS232 voltage levels directly to an ESP GPIO;
- when monitoring a rack from the master console, connect to the console of the battery acting as master;
- keep the inverter communication ports untouched.

See [the installation guide](docs/en/installation.md) for the full setup sequence.

---

# Installation

Add the repository as an ESPHome external component:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]
```

Declare the UART connected to the Pylontech console:

```yaml
uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  data_bits: 8
  parity: NONE
  stop_bits: 1
  rx_buffer_size: 8192
```

The GPIO numbers are examples only. Adapt them to your board and wiring.

Then declare the parent component:

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

The parent handles communication and command scheduling. ESPHome entities are declared separately under `sensor:`, `text_sensor:`, `binary_sensor:`, `button:` and `switch:` using `platform: pylontech`.

---

# Minimal configuration

The following example intentionally exposes only the most useful rack values and a small set of values for battery 1:

```yaml
external_components:
  - source:
      type: git
      url: https://github.com/Dackara/esphome-pylontech
    components: [pylontech]

uart:
  id: pylon_uart
  tx_pin: GPIO17
  rx_pin: GPIO18
  baud_rate: 115200
  rx_buffer_size: 8192

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  enable_getpwr: true
  publish_only_changes: true

sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_voltage:
      name: "Pylontech System Voltage"
    system_current:
      name: "Pylontech System Current"
    system_power:
      name: "Pylontech System Power"
    system_soc:
      name: "Pylontech System SOC"
    system_remaining_energy:
      name: "Pylontech Remaining Energy"
    system_discharge_time_seconds:
      name: "Pylontech Estimated Discharge Time"

  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Battery 1 Voltage"
    current:
      name: "Pylontech Battery 1 Current"
    soc:
      name: "Pylontech Battery 1 SOC"
    temperature:
      name: "Pylontech Battery 1 Temperature"
    getpwr_cell_voltage_delta:
      name: "Pylontech Battery 1 Cell Voltage Delta"

binary_sensor:
  - platform: pylontech
    pylontech_id: pylon
    protocol_online:
      name: "Pylontech Protocol Online"
```

A complete ESPHome node still needs its normal `esphome:`, board, Wi-Fi/API, logger and OTA configuration.

---

# Parent configuration options

| Option | Default | Explanation |
| --- | --- | --- |
| `id` | required | ID used by all Pylontech entity platforms. |
| `uart_id` | required | UART connected to the battery console. |
| `role` | `master` | Expected console role: `master` or `slave`. |
| `update_interval` | `5s` | Interval of the fast polling loop. |
| `enable_getpwr` | `false` | Adds `getpwr` to the regular sequence. Required for the detailed GETPWR cell values. |
| `enable_info` | `false` | Enables automatic INFO retrieval. |
| `info_interval` | `24h` | Interval between automatic INFO sequences. |
| `info_startup_delay` | `0s` | Delay applied after the first successful fast response, not directly after boot. |
| `enable_stat` | `false` | Enables STAT in the slow loop. |
| `enable_bat` | `false` | Enables BAT in the slow loop. |
| `enable_soh` | `false` | Enables SOH in the slow loop. |
| `slow_interval` | `300s` | Interval between enabled slow command families. |
| `publish_only_changes` | `false` | Avoids republishing unchanged values where supported. |
| `memory_mode` | `internal` | Allocation mode for the large buffers owned by this component. |
| `rx_staging_buffer_size` | `4096` | Size in bytes of the component receive staging buffer. |
| `command_gap` | `250ms` | Minimum spacing between queued commands. |
| `enable_login_debug_recovery` | `false` | Automatically sends `login debug` after repeated fast-command failures, subject to the threshold and cooldown below. |
| `login_debug_failure_threshold` | `3` | Number of consecutive fast-command failures required before automatic `login debug` recovery is queued. Allowed range: 1 to 20. |
| `login_debug_recovery_interval` | `24h` | Minimum time between two automatic `login debug` recovery attempts. |
| `enable_us2000b_initialization` | `false` | Runs the US2000B-specific initialization sequence automatically after startup. Use only when this sequence is required by the connected US2000B. |

The full reference, including when each option is useful, is available in [configuration.md](docs/en/configuration.md).

---

# Choosing which command families to enable

Do not start by enabling every command and every entity.

A sensible progression is:

1. configure UART and the parent component;
2. expose system voltage, current, power and SOC;
3. expose voltage, current, SOC and temperature for each battery;
4. enable `getpwr` if you need the detailed cell extrema and delta;
5. enable `info` for identity and firmware information;
6. enable `stat`, `bat` and `soh` only when their detailed data is useful to you;
7. add per-cell lists only if you really want one entity per cell.

Declaring an entity does not create a second UART connection or a second battery object. Sensor and text-sensor declarations for the same `pylontech_id` and `battery` reuse the same internal battery instance.

---

# Manual commands and recovery options

The component exposes optional buttons for one-shot requests: `request_info`, `request_getpwr`, `request_stat`, `request_bat` and `request_soh`. A manual request can be used even when periodic polling for that family is disabled.

Two additional maintenance controls are available:

- `login_debug` sends the console `login debug` command manually;
- `initialize_us2000b` runs the US2000B-specific initialization sequence, temporarily switching the UART to 1200 baud before returning to 115200 baud.

Automatic `login debug` recovery is disabled by default. When enabled, it is triggered only after the configured number of consecutive fast-command failures and respects `login_debug_recovery_interval` before another automatic attempt is allowed. The US2000B automatic initialization option is also disabled by default and should only be enabled on an installation that actually requires it.

The complete behavior of every button and recovery option is documented in [commands and polling](docs/en/commands.md) and [the entity reference](docs/en/entities.md).

---

# System and per-battery entities

## System scope

System entities reference only `pylontech_id` and do not use `battery:`. They represent the complete rack or values aggregated by the parent component.

Typical system entities include:

- system voltage, current, power, SOC and SOH;
- remaining and full charge capacity;
- missing capacity, remaining energy and missing energy;
- estimated charge and discharge time;
- pack voltage, current, SOC and temperature deltas;
- lowest/highest cell voltage and temperature across the rack;
- the battery number and cell index containing each system-wide minimum or maximum;
- runtime role information through `configured_role`, `observed_role` and `role_validation`.

## Battery scope

Battery entities additionally use `battery: 1`, `battery: 2`, and so on.

Typical battery entities include:

- voltage, current, power, SOC and temperatures;
- capacity and energy estimates;
- estimated charge/discharge time;
- lowest/highest cell voltage, delta and indexes from GETPWR;
- cell voltage and temperature lists;
- BAT cell current/SOC/coulomb data;
- INFO identity and firmware text sensors;
- state and event text sensors;
- STAT historical counters.

Every entity is optional. See [the complete public entity reference](docs/en/entities.md) and [`examples/full-public-entities.yaml`](examples/full-public-entities.yaml).

---

# Multiple batteries

Use one parent component for the UART connection, then declare one entity block for each battery address.

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    voltage:
      name: "Pylontech Battery 1 Voltage"
    soc:
      name: "Pylontech Battery 1 SOC"

  - platform: pylontech
    pylontech_id: pylon
    battery: 2
    voltage:
      name: "Pylontech Battery 2 Voltage"
    soc:
      name: "Pylontech Battery 2 SOC"

  - platform: pylontech
    pylontech_id: pylon
    battery: 3
    voltage:
      name: "Pylontech Battery 3 Voltage"
    soc:
      name: "Pylontech Battery 3 SOC"
```

The component accepts battery numbers from 1 to 16. This defines which battery address the entity block listens to; it does not mean every installation necessarily contains or reports 16 batteries.

For more than one battery, packages avoid copying the same declarations repeatedly. Ready-to-use two- and three-battery examples are included.

---

# Estimated energy and remaining time

The component can calculate:

- remaining energy;
- energy missing before full charge;
- estimated time before full discharge;
- estimated time before full charge.

These are derived values, not promises. They depend on the capacity, voltage and current information available at the time of calculation. A load or charge current can change suddenly, so remaining time can also change.

The estimate becomes meaningless around zero current. The component therefore applies its own validity logic instead of presenting a simple division as an exact forecast.

Use these sensors as operational indications for dashboards and automations, not as a substitute for battery protections or energy forecasting based on future loads and solar production.

---

# Memory modes and PVBrain

`memory_mode` controls the allocator used for the large buffers owned by the Pylontech component.

| Mode | Behavior |
| --- | --- |
| `internal` | Keeps the current standard behavior and uses internal-memory allocation. |
| `auto` | Allows allocator fallback and can use external memory when available. |
| `psram` | Uses strict external-memory allocation for the large managed buffers. Requires `psram:`. |
| `psram_aggressive` | Uses PSRAM and reserves more capacity in advance to reduce later reallocations. Requires `psram:`. |

Example:

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram_aggressive
  rx_staging_buffer_size: 8192
```

This setting does **not** move all ESPHome data to PSRAM. It only controls the sizeable buffers managed by this component. ESPHome entities, Wi-Fi, API, web server, task stacks and the UART driver's own buffer remain managed by ESPHome/ESP-IDF.

On a small dedicated ESP, `internal` is normally sufficient. On a heavily loaded ESP32-S3 such as PVBrain, preserving internal RAM can be more valuable than the small access-time advantage of keeping long textual responses in internal memory.

See [memory and PSRAM](docs/en/memory.md) for the detailed behavior of each mode.

---

# Packages and examples

The repository contains several levels of examples so that users do not have to start from a 500-line file.

| Example | Intended use |
| --- | --- |
| [`minimal-one-battery.yaml`](examples/minimal-one-battery.yaml) | The smallest useful configuration for one battery. |
| [`recommended-one-battery.yaml`](examples/recommended-one-battery.yaml) | Important values plus useful optional information without excessive entity count. |
| [`two-batteries-packages.yaml`](examples/two-batteries-packages.yaml) | Reuses the battery package for two addresses. |
| [`three-batteries-packages.yaml`](examples/three-batteries-packages.yaml) | Same structure for three batteries. |
| [`pvbrain-psram.yaml`](examples/pvbrain-psram.yaml) | ESP32-S3 / PVBrain-oriented settings with PSRAM. |
| [`full-public-entities.yaml`](examples/full-public-entities.yaml) | Reference showing all documented canonical public entities. Not the recommended starting point. |

Reusable files are stored in [`examples/packages/`](examples/packages/).

A package lets you define the system or battery entities once, then instantiate the same structure with different substitutions for battery 1, battery 2, battery 3, and so on. See [the packages guide](docs/en/packages.md).

---

# Documentation

| Guide | Contents |
| --- | --- |
| [Documentation index](docs/en/README.md) | Entry point for the complete English documentation. |
| [Installation](docs/en/installation.md) | Hardware, console wiring, UART and first startup. |
| [Configuration reference](docs/en/configuration.md) | Every public parent option and its default value. |
| [Entity reference](docs/en/entities.md) | Every public sensor, text sensor, binary sensor, button and switch. |
| [YamBMS compatibility](docs/en/yambms.md) | Purpose and origin of the 26 per-module inputs required by YamBMS. |
| [Commands and polling](docs/en/commands.md) | `pwrsys`, `pwr`, `getpwr`, `info`, `stat`, `bat` and `soh`. |
| [Examples](docs/en/examples.md) | Choosing between minimal, recommended, multi-battery and full examples. |
| [Packages](docs/en/packages.md) | Reusable package templates for one or more batteries. |
| [Memory and PSRAM](docs/en/memory.md) | `internal`, `auto`, `psram` and `psram_aggressive`. |
| [Protocol notes](docs/en/protocol.md) | User-facing protocol and master/slave behavior. |
| [Troubleshooting](docs/en/troubleshooting.md) | Practical checks when communication does not behave as expected. |

---

# Troubleshooting checklist

When the component does not update, check these points in order:

1. confirm that the ESP is connected to the battery console port, not directly to CAN/RS485;
2. confirm that an RS232-to-TTL transceiver is present where required;
3. verify TX/RX direction and ground;
4. verify `115200 8N1` UART settings;
5. use a sufficiently large ESPHome UART receive buffer; `8192` is a safe value for long responses and loaded installations;
6. verify that `role: master` or `role: slave` matches the console being used;
7. start with only the fast commands and a few entities;
8. enable optional command families one at a time;
9. check `protocol_online`, `system_status`, `last_error` and role-validation entities when declared;
10. do not reduce `command_gap` unless you have a measured reason.

The detailed guide is available in [troubleshooting.md](docs/en/troubleshooting.md).

---

# Acknowledgements

Special thanks to [KJM](https://github.com/kjm5759), whose previous ESPHome work and protocol research served as an important foundation and reference for this project.

Thanks also to [Functionpointer](https://github.com/functionpointer) for previous work around the Pylontech protocol and UART integration concepts.

This project is developed and maintained by **Dackara**. Some code review, optimization discussions and documentation work were assisted by AI tools. Technical choices, validation and publication remain the responsibility of the maintainer.

---

# Disclaimer

This project is not affiliated with Pylontech.

Use it at your own risk. Battery systems can be dangerous when incorrectly wired or configured. This component reads information through the console protocol; it does not replace correct electrical protection, the battery manufacturer's instructions or professional judgement.
