# Changelog

## v1.1.0

Major update focused on memory management, communication robustness, derived measurements, multi-battery monitoring and complete documentation.

### Added

- `psram_aggressive` memory mode for large ESP32-S3 installations that benefit from reserving component buffers in PSRAM at startup.
- Configurable `rx_staging_buffer_size` for the component-managed UART receive staging area.
- Configurable `command_gap` between queued console commands.
- Per-battery online status through `battery_online`.
- Per-battery derived sensors for power, missing capacity, remaining energy, missing energy and estimated charge/discharge time.
- GETPWR cell-voltage minimum, maximum, delta and corresponding cell indexes.
- BAT cell-current delta.
- System-level power, missing capacity, remaining/missing energy and estimated charge/discharge time.
- Pack comparison sensors for voltage, current, SOC and temperature, including the battery containing each minimum and maximum.
- Rack-wide cell-voltage and cell-temperature extrema, deltas, battery numbers and cell indexes.
- Effective `memory_mode` text sensor.
- Configurable receive staging and additional queue protection for long protocol responses.
- Complete English and French documentation.
- Progressive examples for minimal, recommended, multi-battery, package-based, complete and PVBrain/PSRAM configurations.
- Reusable system, battery and 15-cell package templates.

### Changed

- Battery instances shared across `sensor`, `text_sensor` and `binary_sensor` platforms now use ESPHome `CORE.data`.
- Memory allocation behavior was refined for `internal`, `auto`, `psram` and `psram_aggressive`.
- Fast and slow command sequencing was hardened to avoid overlapping console transactions.
- INFO polling starts only after the first successful fast response, even when `info_startup_delay` is `0s`.
- Historical STAT counters use `total_increasing` state classes where appropriate.
- `slow_interval` is now the single public interval for enabled slow command families.
- The example directory is now named `examples/` and contains reusable package templates.

### Fixed

- Runtime deadline comparisons are safe across the `millis()` rollover.
- INFO requests are chained from real command completion instead of fixed blind delays.
- UART processing is limited per loop and adapts line processing to queue pressure.
- Runtime role changes cancel active command sequences before switching behavior.
- Duplicate aliases for the same sensor or STAT field are rejected during YAML validation.
- Per-battery objects are reused consistently when several ESPHome entity platforms target the same battery address.

### Removed

- Deprecated `stat_interval`; use `slow_interval` instead.

## v1.0.0

First official public release.

### Added

- Native ESPHome external component.
- Master mode support.
- Slave mode support.
- PWRSYS support.
- PWR support.
- GETPWR support.
- INFO support.
- STAT support.
- BAT support.
- SOH support.
- Cell voltage monitoring.
- Cell temperature monitoring.
- Cell status monitoring.
- Home Assistant integration.
- Publish-on-change support.
- Login Debug recovery support.
- US2000B initialization support.
- Optional PSRAM memory optimization.
- UART queue protection.
- UART queue diagnostics.
- Protocol diagnostics.
- Runtime role consistency diagnostics.
