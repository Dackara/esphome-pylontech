# Troubleshooting

> [🇫🇷 Version française](../fr/troubleshooting.md)


## Nothing updates

Check the physical layer first:

- correct console port;
- correct RS232-to-TTL adapter;
- TX/RX crossed correctly;
- common reference/ground where required by your adapter;
- `baud_rate: 115200`;
- correct ESP pins.

Then check that the parent component and entity blocks reference the same IDs:

```yaml
pylontech:
  id: pylon

sensor:
  - platform: pylontech
    pylontech_id: pylon
```

## Protocol is online but some entities stay unavailable

Not every command is enabled by default.

- GETPWR entities need `enable_getpwr: true`.
- STAT entities need `enable_stat: true`.
- BAT entities need `enable_bat: true`.
- SOH entities need `enable_soh: true`.
- INFO text sensors need `enable_info: true` or a manual INFO request.

## System values are missing in slave mode

`pwrsys` is a master/system command. If the ESP is connected to a slave console, not all system values are expected to be available.

Use `role: slave` for a slave console and rely on entities that can be inferred from slave-compatible commands.

## Random missing lines or incomplete responses

Increase UART and component buffers:

```yaml
uart:
  rx_buffer_size: 8192

pylontech:
  rx_staging_buffer_size: 8192
```

If the ESP is very loaded, enable PSRAM mode on ESP32-S3:

```yaml
psram:

pylontech:
  memory_mode: psram
```

## Too many entities

Start from the minimal example, not from the full reference example. The full example exists to document keys, not as the recommended production configuration.

Use `publish_only_changes: true` to reduce Home Assistant state churn.

## Remaining time looks unstable

Charge and discharge time are estimates based on current. If current changes, the estimate changes. This is normal.

Use the value as an operational indication, not as a guarantee.
