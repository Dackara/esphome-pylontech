# Memory modes and PSRAM

> [🇫🇷 Version française](../fr/memory.md)

The component owns several sizeable buffers used to receive, queue and parse Pylontech responses. On a small dedicated node this is usually not a problem. On a large ESP32-S3 with hundreds or thousands of entities, preserving internal RAM can improve the stability of the complete ESPHome configuration.

## Available modes

| Mode | Requires `psram:` | Behavior |
| --- | --- | --- |
| `internal` | no | Uses internal-memory allocation for the component-managed buffers. This is the default. |
| `auto` | no | Uses an allocator that accepts external or internal memory, allowing fallback according to platform availability. |
| `psram` | yes | Uses strict external-memory allocation for the component-managed buffers. |
| `psram_aggressive` | yes | Uses the same strict external allocation and reserves the large buffer capacities during startup to reduce later reallocations. |

## What this setting moves

`memory_mode` applies to buffers owned by the Pylontech component: long command responses, the line queue and the component receive staging buffer.

It does not move:

- ESPHome core structures;
- entity metadata;
- FreeRTOS task stacks;
- Wi-Fi, API or web-server buffers;
- the receive buffer owned by the ESPHome UART driver.

## Choosing a mode

- Use `internal` on a dedicated ESP or when internal-memory pressure is not a concern.
- Use `auto` when you want allocator fallback without requiring PSRAM.
- Use `psram` when PSRAM is enabled and preserving internal RAM is the priority.
- Use `psram_aggressive` on a very large ESP32-S3 project such as PVBrain when predictable early allocation is preferable to reallocating long buffers during operation.

## PVBrain example

```yaml
psram:

pylontech:
  id: pylon
  uart_id: pylon_uart
  role: master
  memory_mode: psram_aggressive
  rx_staging_buffer_size: 8192
  publish_only_changes: true
```

PSRAM is slower than internal RAM, but the Pylontech console protocol is not a high-frequency memory workload. In this use case, recovering internal RAM for the rest of a nearly 2000-entity ESPHome configuration is more valuable than the small additional access latency on long protocol buffers.
