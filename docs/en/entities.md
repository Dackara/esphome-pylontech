# Entities reference

> [🇫🇷 Version française](../fr/entities.md)

This page documents every public entity intended for dashboards, automations, normal monitoring and user-facing troubleshooting.

## System sensors

These sensors do not require `battery:`.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `total_num` | index/count | Total number of batteries reported by PWRSYS. |
| `present_num` | index/count | Number of batteries currently present in the rack. |
| `sleep_num` | index/count | Number of batteries reported as sleeping. |
| `system_voltage` | V | Rack voltage reported by PWRSYS. |
| `system_current` | A | Rack current reported by PWRSYS. |
| `system_rc` | Ah | Remaining rack capacity. |
| `system_fcc` | Ah | Full charge capacity of the rack. |
| `system_soc` | % | Rack state of charge. |
| `system_soh` | % | Rack state of health. |
| `highest_voltage` | V | Highest pack voltage reported by PWRSYS. |
| `average_voltage` | V | Average pack voltage reported by PWRSYS. |
| `lowest_voltage` | V | Lowest pack voltage reported by PWRSYS. |
| `highest_temperature` | °C | Highest pack temperature reported by PWRSYS. |
| `average_temperature` | °C | Average pack temperature reported by PWRSYS. |
| `lowest_temperature` | °C | Lowest pack temperature reported by PWRSYS. |
| `recommend_charge_voltage` | V | Charge voltage recommended by the battery system. |
| `recommend_discharge_voltage` | V | Discharge voltage recommended by the battery system. |
| `recommend_charge_current` | A | Charge current recommended by the battery system. |
| `recommend_discharge_current` | A | Discharge current recommended by the battery system. |
| `system_power` | W | Derived rack power: system voltage multiplied by system current. |
| `system_missing_capacity` | Ah | Derived capacity required to reach full charge: FCC minus remaining capacity. |
| `system_remaining_energy` | Wh | Estimated remaining energy: system voltage multiplied by remaining capacity. |
| `system_missing_energy` | Wh | Estimated energy required to reach full charge. |
| `system_charge_time_seconds` | s | Estimated time to full charge. The component uses a system current smoothed over a 60-second basis and publishes `0` when charge current is below 1 A or the rack is not charging. |
| `system_discharge_time_seconds` | s | Estimated remaining discharge time. The component uses a system current smoothed over a 60-second basis and publishes `0` when discharge current is below 1 A or the rack is not discharging. |

## Pack comparison sensors

Calculated from all battery lines received during a PWR cycle.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `pack_voltage_delta` | V | Difference between the highest and lowest pack voltage seen in the current PWR cycle. |
| `pack_current_delta` | A | Difference between the highest and lowest pack current seen in the current PWR cycle. |
| `pack_soc_delta` | % | Difference between the highest and lowest pack SOC. |
| `pack_voltage_min_battery` | index/count | Battery address containing the lowest pack voltage. |
| `pack_voltage_max_battery` | index/count | Battery address containing the highest pack voltage. |
| `pack_current_min_battery` | index/count | Battery address containing the lowest pack current. |
| `pack_current_max_battery` | index/count | Battery address containing the highest pack current. |
| `pack_soc_min_battery` | index/count | Battery address containing the lowest SOC. |
| `pack_soc_max_battery` | index/count | Battery address containing the highest SOC. |
| `pack_temperature_min` | °C | Lowest pack temperature seen in the current PWR cycle. |
| `pack_temperature_max` | °C | Highest pack temperature seen in the current PWR cycle. |
| `pack_temperature_average` | °C | Average pack temperature across batteries seen in the current PWR cycle. |
| `pack_temperature_delta` | °C | Difference between the highest and lowest pack temperature. |
| `pack_temperature_min_battery` | index/count | Battery address containing the lowest pack temperature. |
| `pack_temperature_max_battery` | index/count | Battery address containing the highest pack temperature. |

## Rack-wide cell extrema

These values require GETPWR cell data.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `system_cell_voltage_min` | V | Lowest cell voltage observed across all GETPWR responses in the rack. |
| `system_cell_voltage_max` | V | Highest cell voltage observed across all GETPWR responses in the rack. |
| `system_cell_voltage_delta` | V | Rack-wide cell-voltage delta: highest cell minus lowest cell. |
| `system_cell_voltage_min_battery` | index/count | Battery address containing the lowest cell voltage. |
| `system_cell_voltage_max_battery` | index/count | Battery address containing the highest cell voltage. |
| `system_cell_voltage_min_index` | index/count | Cell index containing the rack-wide minimum voltage. |
| `system_cell_voltage_max_index` | index/count | Cell index containing the rack-wide maximum voltage. |
| `system_cell_temperature_min` | °C | Lowest cell temperature observed across all GETPWR responses. |
| `system_cell_temperature_max` | °C | Highest cell temperature observed across all GETPWR responses. |
| `system_cell_temperature_delta` | °C | Rack-wide cell-temperature delta. |
| `system_cell_temperature_min_battery` | index/count | Battery address containing the lowest cell temperature. |
| `system_cell_temperature_max_battery` | index/count | Battery address containing the highest cell temperature. |
| `system_cell_temperature_min_index` | index/count | Cell index containing the rack-wide minimum temperature. |
| `system_cell_temperature_max_index` | index/count | Cell index containing the rack-wide maximum temperature. |

## Per-battery sensors

All sensors in this section require `battery: <address>`.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `voltage` | V | Pack voltage from PWR. |
| `current` | A | Pack current from PWR. |
| `temperature` | °C | Main pack temperature from PWR. |
| `temperature_low` | °C | Lowest pack temperature reported by PWR. |
| `temperature_high` | °C | Highest pack temperature reported by PWR. |
| `temperature_low_index` | index/count | Coldest probe identifier reported by recent PWR firmware (`Tlow.Id`). Remains unavailable with the legacy PWR format. |
| `temperature_high_index` | index/count | Hottest probe identifier reported by recent PWR firmware (`Thigh.Id`). Remains unavailable with the legacy PWR format. |
| `cell_voltage_low` | V | Lowest cell voltage reported by PWR. |
| `cell_voltage_high` | V | Highest cell voltage reported by PWR. |
| `cell_voltage_low_index` | index/count | Lowest-cell identifier reported by recent PWR firmware (`Vlow.Id`). Remains unavailable with the legacy PWR format. |
| `cell_voltage_high_index` | index/count | Highest-cell identifier reported by recent PWR firmware (`Vhigh.Id`). Remains unavailable with the legacy PWR format. |
| `soc` | % | Pack state of charge. |
| `battery_capacity` | Ah | Nominal module capacity parsed from the `Specification` field returned by INFO, for example `48V/50AH` or `48V/100AH`. Requires `enable_info: true`. |
| `coulomb` | % | Compatibility alias for `soc`; do not declare both. |
| `total_coulomb` | Ah | Total/full capacity from the detailed PWR response. This legacy field is available for `battery: 1` in slave mode; use `battery_capacity` for per-module master polling. |
| `max_voltage` | V | Maximum voltage from the detailed PWR response, available for `battery: 1` in slave mode. |
| `charge_times` | — | Charge-count value from the detailed PWR response, available for `battery: 1` in slave mode. |
| `discharge_sec` | s | Accumulated discharge time from the detailed PWR response, available for `battery: 1` in slave mode. |
| `charge_sec` | s | Accumulated charge time from the detailed PWR response, available for `battery: 1` in slave mode. |
| `mos_temperature` | °C | MOS temperature. |
| `device_address` | index/count | Address reported by the battery. |
| `cell_number` | index/count | Number of cells reported by the battery. |
| `max_charge_current` | A | Maximum charge current reported by the battery. |
| `max_discharge_current` | A | Maximum discharge current reported by the battery. |
| `power` | W | Derived pack power: pack voltage multiplied by pack current. |
| `charging_power` | W | Positive charging part of pack power; otherwise `0`. |
| `discharging_power` | W | Positive magnitude of the discharging part of pack power; otherwise `0`. |
| `errors_bitmask` | 16-bit bitmask | YamBMS error mask derived from active PWR states. `0` means no supported abnormal state is active; see the table below. |
| `cell_ovp` | V | OVP threshold supplied through `configured_value`. This compatibility value is not read by the current console polling. |
| `cell_uvp` | V | UVP threshold supplied through `configured_value`. This compatibility value is not read by the current console polling. |
| `balance_trigger_voltage` | V | Cell-voltage delta which triggers balancing, supplied through `configured_value`. It is neither the balancing start voltage nor the live cell delta. |
| `missing_capacity` | Ah | Derived capacity required to reach full charge. |
| `remaining_energy` | Wh | Estimated remaining energy for the pack. |
| `missing_energy` | Wh | Estimated energy required to reach full charge. |
| `charge_time_seconds` | s | Estimated time to full charge using current and capacity. Publishes `0` when the pack is not charging or current is below 1 A. |
| `discharge_time_seconds` | s | Estimated remaining discharge time using current and capacity. Publishes `0` when the pack is not discharging or current is below 1 A. |

The three compatibility thresholds are required only when their sensors are declared. They are configured independently for each module:

```yaml
sensor:
  - platform: pylontech
    pylontech_id: pylon
    battery: 1
    cell_ovp:
      name: "Battery 1 Cell OVP"
      configured_value: 3.650
    cell_uvp:
      name: "Battery 1 Cell UVP"
      configured_value: 2.800
    balance_trigger_voltage:
      name: "Battery 1 Balance Trigger Voltage"
      configured_value: 0.030
```

The numbers above are examples to verify against the installed model and firmware. The component rejects a UVP value greater than or equal to OVP.

### YamBMS error mask

| Bit | Meaning | Pylontech source used |
| --- | --- | --- |
| 0 | General alarm | Abnormal `Base.St` or `SysAlarm.St`, or an unrecognized state. |
| 1 | Battery high voltage | Voltage state `High`, `OV` or `HV`. |
| 2 | Battery low voltage | Voltage state `Low`, `UV` or `LV`. |
| 3-6 | High/low battery or charge temperature | Temperature states, split by operating direction when known. |
| 7-8 | High discharge/charge current | Abnormal current state, split using `COC`/`DOC`, `Base.St` or current sign. |
| 9 | Contactor | Not produced: no equivalent PWR signal has been demonstrated. |
| 10 | Short circuit | Explicit `SC` or `short` current state. |
| 11 | BMS internal error | Explicit `BMIC`, `Mosfail` or `internal` system state. |
| 12 | Cell imbalance | Explicit state containing `imbalance` or `diff`; ordinary cell spread alone does not create an alarm. |
| 13-15 | Reserved | Always zero. |

## GETPWR per-battery sensors

Enable `enable_getpwr: true` for automatic refresh.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `getpwr_voltage` | V | Pack voltage from GETPWR. |
| `getpwr_current` | A | Pack current from GETPWR. |
| `getpwr_temperature` | °C | Pack temperature from GETPWR. |
| `getpwr_remaining_capacity` | Ah | Remaining capacity from GETPWR. |
| `getpwr_unknown` | — | Compatibility alias for `getpwr_tail_1`; do not declare both. |
| `getpwr_tail_1` | — | First trailing numeric field returned by GETPWR. |
| `getpwr_cycle` | — | Compatibility alias for `getpwr_tail_2`; do not declare both. |
| `getpwr_tail_2` | — | Second trailing numeric field returned by GETPWR. Its exact meaning can vary with firmware. |
| `getpwr_cell_voltage_delta` | V | Per-module `Vmax - Vmin` cell spread found in GETPWR; this is the cell delta suitable for balancing monitoring. |
| `getpwr_cell_voltage_min` | V | Minimum cell voltage found in GETPWR. |
| `getpwr_cell_voltage_max` | V | Maximum cell voltage found in GETPWR. |
| `getpwr_cell_voltage_min_index` | index/count | Index of the cell containing the GETPWR minimum voltage. |
| `getpwr_cell_voltage_max_index` | index/count | Index of the cell containing the GETPWR maximum voltage. |
| `getpwr_cell_temperature_min` | °C | Minimum cell-row temperature found in GETPWR. |
| `getpwr_cell_temperature_max` | °C | Maximum cell-row temperature found in GETPWR. |
| `getpwr_cell_temperature_min_index` | index/count | Cell-row index containing the GETPWR minimum temperature. This is the index reported by the table, not a guaranteed physical probe number. |
| `getpwr_cell_temperature_max_index` | index/count | Cell-row index containing the GETPWR maximum temperature. This is the index reported by the table, not a guaranteed physical probe number. |

## BAT-derived per-battery sensors

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `bat_cell_current_delta` | mA | Difference between the highest and lowest cell current reported by BAT. |

## Cell sensor lists

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `cell_voltages` | V | One voltage sensor per declared cell. `cells` is the legacy alias; do not declare both lists. |
| `cells` | V | Legacy alias for `cell_voltages`; do not declare both. |
| `cell_temperatures` | °C | One temperature sensor per declared cell. |
| `bat_cell_currents` | mA | One BAT current sensor per declared cell. |
| `bat_cell_socs` | % | One BAT SOC sensor per declared cell. |
| `bat_cell_coulombs` | mAh | One BAT coulomb/capacity sensor per declared cell. |
| `soh_cell_counts` | count | One SOH counter sensor per declared cell. |

## STAT convenience sensors

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `stat_cycle_count` | — | Convenience STAT cycle-count sensor. |
| `stat_coulomb` | Ah | Convenience STAT coulomb/capacity sensor. |

## Complete STAT field reference

STAT names are kept close to the labels used by battery firmware. Several names are aliases for the same field and the YAML validator prevents declaring both aliases together.

| YAML key | Unit | Meaning |
| --- | --- | --- |
| `stat_device_address` | — | Battery address returned by STAT. |
| `stat_data_items` | — | Number of normal data items reported by STAT. |
| `stat_hisdata_items` | — | Number of historical data items reported by STAT. |
| `stat_miscdata_items` | — | Number of miscellaneous data items reported by STAT. |
| `stat_charge_count` | — | Cumulative charge counter. |
| `stat_charge_cnt` | — | Alias for `stat_charge_count`; do not declare both. |
| `stat_discharge_count` | — | Cumulative discharge counter. |
| `stat_discharge_cnt` | — | Alias for `stat_discharge_count`; do not declare both. |
| `stat_charge_times` | — | Charge-times counter from STAT. |
| `stat_status_count` | — | Status-event counter. |
| `stat_status_cnt` | — | Alias for `stat_status_count`; do not declare both. |
| `stat_idle_times` | — | Idle-time/event counter. |
| `stat_coc_times` | — | Cumulative STAT counter/value identified by the battery firmware as `COC_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_coc2_times` | — | Cumulative STAT counter/value identified by the battery firmware as `COC2_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_doc_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DOC_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_doc2_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DOC2_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_coca_times` | — | Cumulative STAT counter/value identified by the battery firmware as `COCA_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_doca_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DOCA_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_sc_times` | — | Cumulative STAT counter/value identified by the battery firmware as `SC_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bat_ov_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BAT_OV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bat_hv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BAT_HV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bat_lv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BAT_LV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bat_uv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BAT_UV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bat_slp_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BAT_SLP_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_pwr_ov_times` | — | Cumulative STAT counter/value identified by the battery firmware as `PWR_OV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_pwr_hv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `PWR_HV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_pwr_lv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `PWR_LV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_pwr_uv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `PWR_UV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_pwr_slp_times` | — | Cumulative STAT counter/value identified by the battery firmware as `PWR_SLP_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_cot_times` | — | Cumulative STAT counter/value identified by the battery firmware as `COT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_cut_times` | — | Cumulative STAT counter/value identified by the battery firmware as `CUT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_dot_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DOT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_dut_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DUT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_cht_times` | — | Cumulative STAT counter/value identified by the battery firmware as `CHT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_clt_times` | — | Cumulative STAT counter/value identified by the battery firmware as `CLT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_dht_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DHT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_dlt_times` | — | Cumulative STAT counter/value identified by the battery firmware as `DLT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_shut_times` | — | Cumulative STAT counter/value identified by the battery firmware as `SHUT_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_reset_times` | — | Cumulative STAT counter/value identified by the battery firmware as `RESET_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_rv_times` | — | Cumulative STAT counter/value identified by the battery firmware as `RV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_input_ov_times` | — | Cumulative STAT counter/value identified by the battery firmware as `INPUT_OV_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_soh_times` | — | Cumulative STAT counter/value identified by the battery firmware as `SOH_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_bmicerr_times` | — | Cumulative STAT counter/value identified by the battery firmware as `BMICERR_TIMES`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_cycle_times` | — | Cycle counter returned in STAT. |
| `stat_soh` | % | SOH value returned in the STAT table. |
| `stat_pwr_percent` | % | Power percentage returned in the STAT table. |
| `stat_pwr_coulomb` | Ah | Power coulomb/capacity value returned in STAT. |
| `stat_dsg_cap` | Ah | Discharge-capacity value returned in STAT. |
| `stat_ht_half_c_count` | — | Cumulative STAT counter/value identified by the battery firmware as `HT_HALF_C_COUNT`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_ht_05c_cnt` | — | Alias for `stat_ht_half_c_count`; do not declare both. |
| `stat_lt_half_c_count` | — | Cumulative STAT counter/value identified by the battery firmware as `LT_HALF_C_COUNT`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_lt_05c_cnt` | — | Alias for `stat_lt_half_c_count`; do not declare both. |
| `stat_ht_count` | — | Cumulative STAT counter/value identified by the battery firmware as `HT_COUNT`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_ht_cnt` | — | Alias for `stat_ht_count`; do not declare both. |
| `stat_lt_count` | — | Cumulative STAT counter/value identified by the battery firmware as `LT_COUNT`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_lt_cnt` | — | Alias for `stat_lt_count`; do not declare both. |
| `stat_lv_count` | — | Cumulative STAT counter/value identified by the battery firmware as `LV_COUNT`. The component exposes the value without inventing a model-independent interpretation. |
| `stat_lv_cnt` | — | Alias for `stat_lv_count`; do not declare both. |
| `stat_lifewarn_times` | — | Lifetime warning counter. |
| `stat_lifealarm_times` | — | Lifetime alarm counter. |

## Binary sensors

| YAML key | Scope | Meaning |
| --- | --- | --- |
| `protocol_online` | system | Global protocol connectivity state. It becomes online after a complete valid response and returns offline after repeated failures. |
| `battery_online` | battery | Presence state for the selected battery address. A battery is marked offline after three presence cycles without being seen. |
| `equalizing` | battery | True when at least one BAT row reports a non-normal balance state. Updated only after a complete BAT response containing a balance field and requires `enable_bat: true`; without that field, the entity remains unavailable instead of publishing a false inactive state. |
| `charging_allowed` | battery | Charge permission derived from PWR voltage, current, temperature and alarm states. It is not inferred from whether the battery is currently charging. An ambiguous alarm blocks charge conservatively. |
| `discharging_allowed` | battery | Discharge permission derived from PWR voltage, current, temperature and alarm states. It is not inferred from whether the battery is currently discharging. An ambiguous alarm blocks discharge conservatively. |

The two permission entities are conservative YamBMS-compatible proxies. The unindexed `pwr` table does not expose separate charge-FET and discharge-FET ON/OFF flags, so these entities must not be described as direct MOSFET measurements.

## Text sensors

| YAML key | Scope | Meaning |
| --- | --- | --- |
| `system_status` | system | Human-readable status from PWRSYS or the available fast command path. |
| `last_command` | system | Name of the last command completed by the component. |
| `last_error` | system | Last communication or protocol error useful for user troubleshooting. |
| `configured_role` | system | Role currently configured in YAML or selected at runtime. |
| `observed_role` | system | Role inferred from the shape of the received PWR data. |
| `role_validation` | system | Runtime consistency result between configured and observed role: `OK`, `Mismatch` or `Not checked`. |
| `memory_mode` | system | Effective component memory mode. |
| `base_state` | battery | Base operating state. |
| `voltage_state` | battery | Voltage state. |
| `current_state` | battery | Current state. |
| `temperature_state` | battery | Temperature state. |
| `coulomb_state` | battery | Capacity/coulomb state. |
| `soh_state` | battery | SOH state. |
| `heater_state` | battery | Heater state. |
| `protect_ena` | battery | Protection-enable state. |
| `bat_events` | battery | Battery events returned by the protocol. |
| `power_events` | battery | Power events returned by the protocol. |
| `system_fault` | battery | System fault text returned for the battery. |
| `manufacturer` | battery / INFO | Manufacturer. |
| `device_name` | battery / INFO | Device name. |
| `board` | battery / INFO | Board identifier. |
| `board_version` | battery / INFO | Board version. |
| `main_soft_version` | battery / INFO | Main software version. |
| `soft_version` | battery / INFO | Software version. |
| `boot_version` | battery / INFO | Bootloader version. |
| `comm_version` | battery / INFO | Communication firmware version. |
| `release_date` | battery / INFO | Firmware release date. |
| `barcode` | battery / INFO | Barcode or serial-like identifier. |
| `specification` | battery / INFO | Battery specification string. |
| `epon_port_rate` | battery / INFO | EPON port rate reported by INFO. |
| `console_port_rate` | battery / INFO | Console port rate reported by INFO. |
| `battery_voltage_state` | battery / PWR | Battery voltage state from the PWR row tail (`B.V.St`). |
| `battery_temperature_state` | battery / PWR | Battery temperature state from the PWR row tail (`B.T.St`). |
| `mos_state` | battery / PWR | MOS temperature state from PWR (`M.T.St`); this field is not the direct ON/OFF state of the charge and discharge MOSFETs. |
| `system_alarm_state` | battery / PWR | System alarm state (`SysAlarm.St`) available in the recent PWR format. |
| `cell_voltage_states` | battery list | One voltage-state text entity per declared cell. |
| `cell_temperature_states` | battery list | One temperature-state text entity per declared cell. |
| `bat_cell_balance_states` | battery list | One balance-state text entity per declared cell. |
| `soh_cell_statuses` | battery list | One SOH-status text entity per declared cell. |

## Buttons

| YAML key | Meaning |
| --- | --- |
| `request_info` | Starts an INFO request immediately when the console is available. |
| `request_getpwr` | Starts a GETPWR sequence. |
| `request_stat` | Starts a STAT sequence. |
| `request_bat` | Starts a BAT sequence. |
| `request_soh` | Starts a SOH sequence. |
| `login_debug` | Sends the console `login debug` recovery command. Useful on models/firmwares that require debug mode before some console commands. |
| `initialize_us2000b` | Runs the optional US2000B initialization sequence, temporarily using 1200 baud before restoring the configured UART speed. Use only on US2000B when needed. |

## Switch

| YAML key | Meaning |
| --- | --- |
| `force_slave_mode` | Changes the component role at runtime. Active sequences are cancelled before the new role is applied. |

## Which command must be enabled?

| Data family | Automatic option |
| --- | --- |
| PWR / PWRSYS | Always handled by the fast loop. |
| GETPWR | `enable_getpwr: true` |
| INFO | `enable_info: true` |
| STAT | `enable_stat: true` |
| BAT | `enable_bat: true` |
| SOH | `enable_soh: true` |

Manual buttons can request a disabled family once without enabling its periodic polling.
