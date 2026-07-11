# Commands and polling model

> [🇫🇷 Version française](../fr/commands.md)

The component separates frequent operating commands from longer information and maintenance commands. It sends one console command at a time, waits for completion and the prompt, then applies `command_gap` before the next queued transmission.

## Fast loop

The fast loop is driven by `update_interval`, which defaults to `5s`.

| Command | Use |
| --- | --- |
| `pwrsys` | Rack/system data when connected in master mode. |
| `pwr` | Regular operating data for the batteries. |
| `getpwr` | Detailed power and cell data when `enable_getpwr` is enabled. |

The component follows the command path appropriate for `role: master` or `role: slave`. Fast values are the normal source for dashboards and automations.

## INFO schedule

`enable_info` enables automatic INFO sequences. INFO provides identity, board, firmware, barcode and port information.

The first INFO request is never sent blindly at boot. `info_startup_delay` begins only after the first successful fast response. Later automatic INFO sequences use `info_interval`, which defaults to `24h`.

## Slow loop

STAT, BAT and SOH share the slow scheduler controlled by `slow_interval`, which defaults to `300s`.

| Command | Enable option | Use |
| --- | --- | --- |
| `stat` | `enable_stat` | Historical counters and long-term statistics. |
| `bat` | `enable_bat` | Detailed battery and per-cell state data. |
| `soh` | `enable_soh` | SOH-related per-cell data. |

Only enable a family when at least one declared entity requires it.

## Manual request buttons

| Button key | Action |
| --- | --- |
| `request_info` | Requests one INFO sequence. |
| `request_getpwr` | Requests one GETPWR sequence. |
| `request_stat` | Requests one STAT sequence. |
| `request_bat` | Requests one BAT sequence. |
| `request_soh` | Requests one SOH sequence. |

If another sequence is active, the request is queued. A button can request a disabled family once without enabling periodic polling.

```yaml
button:
  - platform: pylontech
    pylontech_id: pylon
    request_info:
      name: "Pylontech Request INFO"
    request_getpwr:
      name: "Pylontech Request GETPWR"
    request_stat:
      name: "Pylontech Request STAT"
    request_bat:
      name: "Pylontech Request BAT"
    request_soh:
      name: "Pylontech Request SOH"
```

## Login Debug

The `login_debug` button sends the console command manually. Automatic recovery can be enabled with:

```yaml
pylontech:
  enable_login_debug_recovery: true
  login_debug_failure_threshold: 3
  login_debug_recovery_interval: 24h
```

The automatic path counts consecutive failures of the fast commands. Once the threshold is reached, `login debug` is queued only if the configured recovery interval has elapsed. After the command, the fast sequence is tried again.

## US2000B initialization

The `initialize_us2000b` button runs the model-specific sequence on demand. `enable_us2000b_initialization: true` runs it automatically shortly after startup.

The sequence temporarily changes the UART to 1200 baud, sends the US2000B initialization frame, restores 115200 baud, sends `login debug`, then resumes normal polling. Use it only for a US2000B installation that requires this behavior.

## Command spacing

`command_gap` defaults to `250ms` and prevents queued console commands from being transmitted back-to-back. Keep the default unless measurements on the connected battery justify a change.

```yaml
pylontech:
  command_gap: 250ms
```

## Runtime role switch

The optional `force_slave_mode` switch changes the component role at runtime. Active and queued sequences are cancelled before the new role is applied, then polling restarts with the corresponding command path.
