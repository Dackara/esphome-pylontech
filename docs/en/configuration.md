# Configuration reference

> [🇫🇷 Version française](../fr/configuration.md)

## Parent component

The parent component is declared under `pylontech:`.

```yaml
pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
```

| Option | Type | Default | Description |
| --- | --- | --- | --- |
| `id` | ID | required | ESPHome ID of the parent component. All Pylontech entity platforms reference this ID through `pylontech_id`. |
| `uart_id` | ID | required | UART connected to the Pylontech console. |
| `role` | `master` / `slave` | `master` | Selects the console behavior expected by the component. |
| `update_interval` | time | `5s` | Interval of the fast polling loop inherited from ESPHome `PollingComponent`. |
| `enable_getpwr` | boolean | `false` | Adds GETPWR to the regular fast sequence. Required for detailed GETPWR cell values and rack-wide cell extrema. |
| `enable_info` | boolean | `false` | Enables periodic INFO sequences. |
| `info_interval` | time | `24h` | Time between two automatic INFO sequences. |
| `info_startup_delay` | time | `0s` | Delay between the first successful fast response and the first automatic INFO sequence. This delay is not counted directly from boot. |
| `enable_stat` | boolean | `false` | Enables STAT in the slow sequence. |
| `enable_bat` | boolean | `false` | Enables BAT in the slow sequence. |
| `enable_soh` | boolean | `false` | Enables SOH in the slow sequence. |
| `slow_interval` | time | `300s` | Interval between automatic slow sequences containing the enabled STAT, BAT and SOH families. |
| `publish_only_changes` | boolean | `false` | Avoids republishing an identical sensor or text-sensor value when the component can compare it with the previous publication. |
| `enable_login_debug_recovery` | boolean | `false` | Enables automatic `login debug` recovery after repeated fast-command failures. |
| `login_debug_failure_threshold` | integer | `3` | Consecutive fast-command failures required before automatic recovery is queued. Allowed range: 1 to 20. |
| `login_debug_recovery_interval` | time | `24h` | Minimum time between two automatic `login debug` recovery attempts. |
| `enable_us2000b_initialization` | boolean | `false` | Runs the US2000B-specific initialization sequence automatically after startup. Use only when required by the connected US2000B. |
| `memory_mode` | enum | `internal` | Allocation mode used by the large buffers owned by this component. |
| `rx_staging_buffer_size` | integer | `4096` | Size in bytes of the component-managed UART receive staging buffer. Allowed range: 512 to 65535. |
| `command_gap` | time | `250ms` | Minimum spacing applied between queued console commands. |

## Role selection

Use `role: master` when the ESP is connected to the console of the rack master. Use `role: slave` when it is connected to a slave console. Both modes are supported; the difference is the command path used by the fast loop and the availability of rack-level data such as PWRSYS.

The optional `configured_role`, `observed_role` and `role_validation` text sensors describe the runtime configuration and the response format actually seen by the component.

## Command families

The fast loop handles PWR/PWRSYS and optional GETPWR data. It is intended for operating values used in dashboards and automations.

INFO has its own long interval. STAT, BAT and SOH share `slow_interval`. Enable only the families required by the entities you declare. Manual buttons can request any family once without enabling its periodic polling.

## Recovery options

`enable_login_debug_recovery` is intended for consoles or firmwares that stop accepting some fast commands until `login debug` is sent. The component counts fast-command failures, waits for `login_debug_failure_threshold`, and then queues the recovery command if the cooldown defined by `login_debug_recovery_interval` has elapsed.

The configured UART must use 115200 baud, 8 data bits, no parity and 1 stop bit (115200 8N1). ESPHome now rejects mismatches during configuration validation, before compiling. The temporary 1200-baud US2000B sequence does not change this YAML requirement.

`enable_us2000b_initialization` performs a model-specific startup sequence: the UART is temporarily switched to 1200 baud, an initialization frame is sent, then normal 115200-baud operation and `login debug` are restored. Do not enable it on other models simply as a precaution.

## Memory mode

`memory_mode` accepts:

```yaml
memory_mode: internal
memory_mode: auto
memory_mode: psram
memory_mode: psram_aggressive
```

`psram` and `psram_aggressive` require ESPHome `psram:`. See [memory and PSRAM](memory.md) for the exact allocation behavior.

## Entity platforms

All entity platforms use `platform: pylontech` and reference the parent with `pylontech_id`.

System entity:

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    system_soc:
      name: "Pylontech System SOC"
```

Battery entity:

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    soc:
      name: "Pylontech Battery 1 SOC"
```

`battery` is required for every per-battery entity and accepts addresses from 1 to 16. System entities do not use `battery:`.
