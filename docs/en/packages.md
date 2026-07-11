# Using ESPHome packages

> [🇫🇷 Version française](../fr/packages.md)

Packages avoid copying the same Pylontech entity block for every battery. Reusable system, battery and cell templates are stored in `examples/packages/`.

## Local include with variables

```yaml
packages:
  pylon_battery_1: !include
    file: packages/pylontech_battery_recommended.yaml
    vars:
      pylontech_id: pylon
      battery: "1"
      prefix: Pylontech Battery 1

  pylon_battery_2: !include
    file: packages/pylontech_battery_recommended.yaml
    vars:
      pylontech_id: pylon
      battery: "2"
      prefix: Pylontech Battery 2
```

The package uses `${pylontech_id}`, `${battery}` and `${prefix}`. The same definition can therefore be instantiated repeatedly with a different address and entity-name prefix.

## Included packages

| Package | Purpose |
| --- | --- |
| `pylontech_system_minimal.yaml` | Essential rack values. |
| `pylontech_system_recommended.yaml` | Useful rack values, estimates, deltas and status entities. |
| `pylontech_battery_minimal.yaml` | Voltage, current, SOC, temperature, cell delta and online state for one battery. |
| `pylontech_battery_recommended.yaml` | Balanced entity set for normal daily use. |
| `pylontech_battery_cells_15s.yaml` | Fifteen cell-voltage entities ready to declare. Requires GETPWR. |
| `pylontech_battery_full_public.yaml` | Complete per-battery public entity reference using canonical keys. |

## Requirements

The file including the packages must already declare:

- `external_components:`;
- the UART;
- the parent `pylontech:` component using the ID passed as `pylontech_id`;
- the required automatic command families, or equivalent manual requests.

Packages merge their `sensor:`, `text_sensor:` and `binary_sensor:` blocks into the rest of the ESPHome YAML.
