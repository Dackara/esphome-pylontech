# Protocol notes

> [🇫🇷 Version française](../fr/protocol.md)

The component uses the text protocol exposed by the Pylontech console port. It does not replace the CAN or RS485 communication between the battery rack and the inverter.

## Master and slave

A Pylontech rack uses a master battery and one or more slave batteries. Both `master` and `slave` roles are supported by the component.

- In `master` mode, the fast loop uses `pwrsys` for rack-level data, then `pwr` for battery data.
- In `slave` mode, `pwrsys` is not sent; the component uses the command path available from the slave console.
- `configured_role`, `observed_role` and `role_validation` show at runtime whether the selected role matches the format of the received PWR responses.

## Command families

- `pwrsys` provides rack-level data from the master side.
- `pwr` provides regular battery operating data.
- `getpwr` provides detailed power and cell data.
- `info` provides identity and firmware data.
- `stat` provides historical counters.
- `bat` provides detailed battery and cell states.
- `soh` provides state-of-health data.

## Sequencing

The component sends one command, waits for the complete response and the console prompt, then respects `command_gap` before the next command. It does not flood the console with concurrent requests.

Long INFO responses are processed directly byte by byte. Other lines pass through a queue and a receive staging buffer, with a bounded amount of work during each ESPHome loop iteration.

## Derived values

Some entities are calculated from values already received rather than copied directly from a protocol field:

- power from voltage and current;
- missing capacity from full charge capacity and remaining capacity;
- remaining and missing energy from capacity and voltage;
- charge/discharge time from capacity and current;
- voltage, current, SOC and temperature deltas from minimum and maximum values.

Remaining times are estimates. The system calculation uses a smoothed current; the per-battery calculation uses the latest available data.
