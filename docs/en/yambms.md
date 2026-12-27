# Per-module YamBMS compatibility

This page describes the 26 inputs currently required by `bms_combine.yaml` when each physical Pylontech module is represented as a separate YamBMS BMS. This component does not embed YamBMS or modify its files; it only exposes data for a future adapter package.

## Entity matrix

| YamBMS input | Purpose in YamBMS | Pylontech entity | Origin |
| --- | --- | --- | --- |
| `online_status` | Adds or removes the module from the combination. | `battery_online` | Native PWR |
| `charging_allowed` | Allows the module maximum charge current to be included. | `charging_allowed` | Conservative derivation |
| `discharging_allowed` | Allows the module maximum discharge current to be included. | `discharging_allowed` | Conservative derivation |
| `equalizing` | Reports that at least one module is balancing. | `equalizing` | Derived from BAT |
| `total_voltage` | Contributes to the representative group voltage. | `voltage` | Native PWR |
| `current` | Is added to the currents of the other modules. | `current` | Native PWR |
| `power` | Is added to the power of the other modules. | `power` | Calculated `V x A` |
| `battery_soc` | Module SOC input; final YamBMS SOC is capacity-based. | `soc` | Native PWR |
| `battery_soh` | Contributes to combined SOH. | `stat_soh` | Native STAT |
| `battery_capacity` | Weights SOC and provides installed capacity. | `battery_capacity` | Parsed from INFO |
| `battery_capacity_remaining` | Is summed and used for combined SOC. | `getpwr_remaining_capacity` | Native GETPWR |
| `charging_cycles` | Contributes to the combined cycle count. | `stat_cycle_times` | Native STAT |
| `max_charge_current` | Is added only while charging is allowed. | `max_charge_current` | Native INFO |
| `max_discharge_current` | Is added only while discharging is allowed. | `max_discharge_current` | Native INFO |
| `min_cell_voltage` | Becomes the group minimum when applicable. | `cell_voltage_low` | Native PWR |
| `max_cell_voltage` | Becomes the group maximum when applicable. | `cell_voltage_high` | Native PWR |
| `min_voltage_cell` | Identifies the minimum-voltage cell. | `cell_voltage_low_index` | PWR, then GETPWR |
| `max_voltage_cell` | Identifies the maximum-voltage cell. | `cell_voltage_high_index` | PWR, then GETPWR |
| `min_temperature` | Becomes the group minimum temperature. | `temperature_low` | Native PWR |
| `max_temperature` | Becomes the group maximum temperature. | `temperature_high` | Native PWR |
| `min_temperature_sensor` | Identifies the source of the minimum temperature. | `temperature_low_index` | PWR, then GETPWR |
| `max_temperature_sensor` | Identifies the source of the maximum temperature. | `temperature_high_index` | PWR, then GETPWR |
| `cell_ovp` | High threshold used by automatic charge limiting. | `cell_ovp` (unavailable) | YamBMS variable |
| `cell_uvp` | Low threshold used by automatic discharge limiting. | `cell_uvp` (unavailable) | YamBMS variable |
| `balance_trigger_voltage` | Cell delta used by automatic charge-voltage logic. | `balance_trigger_voltage` (unavailable) | YamBMS variable |
| `yambms_errors_bitmask` | ORs active module alarms and forwards them to the inverter. | `errors_bitmask` | Derived from PWR states |

`charging_power` and `discharging_power` are also available, but are not part of the current 26 combination prerequisites.

## Important details

- `battery_capacity` parses the number immediately preceding `AH` in `Specification`; `48V/100AH` therefore publishes `100 Ah` for a US5000.
- Indexed PWR identifiers use zero-based cell rows, verified against the two US5000 B69.26.0.0 BAT captures. The four published indices are converted to 1-based (raw 0 becomes 1), consistent with BAT, SOH and unchanged GETPWR fallback. Temperature indices identify a cell row reporting that temperature, not a guaranteed physical probe number. Invalid or unavailable PWR indices fall back to GETPWR; if neither provides an index it remains unavailable. This changes previously published raw PWR indices by +1.
- `charging_allowed` and `discharging_allowed` are not copies of the current `Charge` or `Dischg` activity. They use active voltage, current, temperature and alarm states. An ambiguous alarm or missing essential status on a responding module sets bit 0 (General Alarm), preserves other recognized bits and blocks both directions on the first publication. An absent module retains unavailable measurements. Optional columns absent on legacy firmware are not by themselves an alarm.
- The unindexed PWR table does not expose separate CFET and DFET ON/OFF bits. The permission entities are conservative proxies, not direct MOSFET measurements.
- `cell_ovp`, `cell_uvp` and `balance_trigger_voltage` are YamBMS parameters. Live minimum, maximum or GETPWR cell delta values are not substitutes for them.
- `errors_bitmask` translates identifiable active states and flags unknown essential status through bit 0. The contactor bit is not produced because no equivalent PWR signal has been demonstrated.

Enable `enable_info`, `enable_getpwr`, `enable_stat` and `enable_bat` for the module data. Configure the three thresholds through YamBMS variables. When a module returns after a failed PWR cycle, enabled polling refreshes its measurements.

Verified reference: [YamBMS `bms_combine.yaml`](https://github.com/Sleeper85/esphome-yambms/blob/main/packages/bms/bms_combine.yaml).
