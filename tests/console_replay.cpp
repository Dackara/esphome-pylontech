#include "pylontech.h"

#include <cassert>
#include <fstream>
#include <iostream>

using namespace esphome;
using namespace esphome::pylontech;

class Console : public PylontechComponent {
 public:
  void pwr() {
    this->pending_tx_command_active_ = false;
    this->start_response_capture_("pwr");
    this->perform_write_console_command_("pwr");
  }
  void info(uint8_t address, const std::string &line) {
    this->active_info_address_ = address;
    this->process_info_line_(line);
    this->active_info_address_ = 0;
  }
  void getpwr(uint8_t address) {
    replay_clock += 250;
    this->send_getpwr_for_address_(address);
  }
  void stat(uint8_t address) { this->send_stat_for_address_(address); }
  void bat(uint8_t address) {
    replay_clock += 250;
    this->send_bat_for_address_(address);
  }
  using PylontechComponent::dispatch_line_;
  using PylontechComponent::next_battery_address_;
  bool refresh_queued() const { return this->pending_info_request_ && this->pending_slow_request_; }
};

struct Module {
  explicit Module(Console &console, uint8_t address) : battery(address) {
    console.register_battery(&battery);
    battery.set_online_binary_sensor(&online);
    battery.set_charging_allowed_binary_sensor(&charge);
    battery.set_discharging_allowed_binary_sensor(&discharge);
    battery.set_equalizing_binary_sensor(&equalizing);
    battery.set_voltage_sensor(&voltage);
    battery.set_soc_sensor(&soc);
    battery.set_charging_power_sensor(&charging_power);
    battery.set_discharging_power_sensor(&discharging_power);
    battery.set_errors_bitmask_sensor(&errors);
    battery.set_battery_capacity_sensor(&capacity);
    battery.set_max_charge_current_sensor(&charge_limit);
    battery.set_max_discharge_current_sensor(&discharge_limit);
    battery.set_getpwr_remaining_capacity_sensor(&remaining);
    battery.set_total_coulomb_sensor(&total_coulomb);
    battery.set_cell_voltage_low_index_sensor(&vmin);
    battery.set_cell_voltage_high_index_sensor(&vmax);
    battery.set_temperature_low_index_sensor(&tmin);
    battery.set_temperature_high_index_sensor(&tmax);
    battery.set_cell_voltage_low_sensor(&vlow);
    battery.set_cell_voltage_high_sensor(&vhigh);
    battery.set_temperature_low_sensor(&tlow);
    battery.set_temperature_high_sensor(&thigh);
    for (uint8_t cell = 1; cell <= PYLONTECH_MAX_CELLS; ++cell) {
      battery.set_cell_voltage_sensor(cell, &bat_voltage[cell - 1]);
      battery.set_cell_temperature_sensor(cell, &bat_temperature[cell - 1]);
    }
    battery.set_getpwr_cell_voltage_min_index_sensor(&getpwr_vmin);
    battery.set_getpwr_cell_temperature_min_index_sensor(&getpwr_tmin);
    battery.set_cell_ovp_sensor(&ovp, 3.65f);
    battery.set_cell_uvp_sensor(&uvp);
    battery.set_balance_trigger_voltage_sensor(&trigger);
    battery.set_stat_field_sensor(39, &cycles);
    battery.set_stat_field_sensor(40, &soh);
  }

  PylontechBattery battery;
  binary_sensor::BinarySensor online, charge, discharge, equalizing;
  sensor::Sensor voltage, soc, charging_power, discharging_power, errors, capacity, charge_limit, discharge_limit;
  sensor::Sensor remaining, total_coulomb, vmin, vmax, tmin, tmax, getpwr_vmin, getpwr_tmin, ovp, uvp, trigger;
  sensor::Sensor cycles, soh, vlow, vhigh, tlow, thigh;
  sensor::Sensor bat_voltage[PYLONTECH_MAX_CELLS], bat_temperature[PYLONTECH_MAX_CELLS];
};

constexpr auto COMPLETE = "Command completed successfully";
constexpr auto LEGACY = "1 49726 -3037 29300 26000 26600 3315 3316 Dischg Normal Normal Normal 96% "
                        "2026-07-17 01:20:56 Normal Normal - -";
constexpr auto INDEXED = "1 49423 0 21600 19300 8 19700 0 3294 0 3295 1 Idle Normal Normal Normal 60% "
                         "2026-10-12 19:36:03 Normal Normal 21500 Normal Normal";

void test_presence_and_info() {
  Console console;
  Module one(console, 1), two(console, 2);
  console.set_publish_only_changes(true);
  console.set_enable_info(true);
  console.set_enable_stat(true);
  one.battery.setup();
  assert(std::isnan(one.charge_limit.state) && std::isnan(one.voltage.state));
  assert(std::isnan(one.ovp.state) && std::isnan(one.uvp.state) && std::isnan(one.trigger.state));
  assert(!one.online.has_state() && !one.charge.has_state() && !one.equalizing.has_state());
  console.pwr();
  console.dispatch_line_(LEGACY);
  console.dispatch_line_("2 - - - - - - - Absent - - -");
  assert(!one.online.has_state() && !two.online.has_state());
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && two.online.has_state() && !two.online.state);
  assert(console.next_battery_address_(1) == 0);
  assert(one.errors.has_state() && one.errors.state == 0);
  assert(one.charge.state && one.discharge.state && std::isnan(one.vmin.state));
  assert(one.charging_power.state == 0 && one.discharging_power.state > 0);
  console.info(1, "Max Charge Curr: -");
  console.info(1, "Max Dischg Curr: unknown");
  assert(std::isnan(one.charge_limit.state) && std::isnan(one.discharge_limit.state));
  console.info(1, "Max Charge Curr: 0 mA");
  console.info(1, "Max Dischg Curr: -105000mA");
  console.info(1, "Specification: 48V/100AH");
  assert(one.charge_limit.state == 0 && one.discharge_limit.state == 105 && one.capacity.state == 100);
  console.info(1, "Max Charge Curr:");
  console.info(1, "Max Dischg Curr: N/A (code 10)");
  assert(std::isnan(one.charge_limit.state) && std::isnan(one.discharge_limit.state));
  console.info(1, "Max Dischg Curr: -105000mA");
  console.pwr();
  console.dispatch_line_(LEGACY);
  assert(console.fire_timeout("response_capture_timeout"));
  assert(!one.online.state && !one.charge.state && !one.discharge.state);
  assert(std::isnan(one.errors.state) && std::isnan(one.capacity.state) && std::isnan(one.discharge_limit.state));
  console.dispatch_line_(INDEXED);
  console.dispatch_line_(COMPLETE);
  assert(!one.online.state && std::isnan(one.voltage.state) && std::isnan(one.vmin.state));
  console.pwr();
  console.dispatch_line_(INDEXED);
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.voltage.state > 49 && one.vmin.state == 1 && one.tmax.state == 1);
  assert(std::isnan(one.charge_limit.state) && console.refresh_queued());
  assert(one.errors.state == 0 && !one.equalizing.has_state());
  console.pwr();
  console.dispatch_line_("Unknown command: 'pwr'");
  assert(!one.online.state);
}

void test_index_fallback_and_balance() {
  Console console;
  Module one(console, 1), two(console, 2);
  console.pwr();
  console.dispatch_line_(LEGACY);
  console.dispatch_line_(COMPLETE);
  console.getpwr(1);
  console.dispatch_line_("49768# -2632# 29300# 0# Dischg# Normal# Normal# Normal#");
  console.dispatch_line_("-# 15000# Normal# Normal#");
  console.dispatch_line_("3318# # Normal# Normal#");
  console.dispatch_line_("3317# 0# Normal# Normal#");
  console.dispatch_line_("3320# -500# Normal# Normal#");
  console.dispatch_line_("0#");
  console.dispatch_line_("666#");
  console.dispatch_line_(COMPLETE);
  assert(one.remaining.has_state() && one.remaining.state == 0);
  assert(one.vmin.state == 3 && one.vmax.state == 4 && one.tmin.state == 4 && one.tmax.state == 3);
  assert(one.getpwr_vmin.state == 3 && one.getpwr_tmin.state == 4 && std::isnan(two.vmin.state));
  console.pwr();
  console.dispatch_line_("1 49423 0 21600 19300 - 19700 0 3294 0 3295 - Idle Normal Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.vmin.state == 1 && one.vmax.state == 4 && one.tmin.state == 4 && one.tmax.state == 1);
  console.bat(1);
  console.dispatch_line_("0 3318 0 20000 Idle Normal Normal Normal 60% 1000 mAh -");
  console.dispatch_line_(COMPLETE);
  assert(!one.equalizing.has_state());
  console.bat(1);
  console.dispatch_line_("0 3318 0 20000 Idle Normal Normal Normal 60% 1000 mAh N");
  console.dispatch_line_(COMPLETE);
  assert(one.equalizing.has_state() && !one.equalizing.state);
  console.getpwr(1);
  console.dispatch_line_("3316#");
  console.dispatch_line_("3312#");
  console.dispatch_line_("3319#");
  console.dispatch_line_(COMPLETE);
  assert(one.getpwr_vmin.state == 2 && std::isnan(one.tmin.state) && one.vmin.state == 1);
  console.pwr();
  console.dispatch_line_(COMPLETE);
  assert(std::isnan(one.vmin.state) && std::isnan(one.getpwr_vmin.state) && !one.equalizing.has_state());
}

void test_pwr_index_bounds_and_invalid_tokens() {
  Console console;
  Module one(console, 1);
  console.pwr();
  console.dispatch_line_("1 49423 0 21600 19300 15 19700 0 3294 0 3295 15 Idle Normal Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.vmin.state == 1 && one.vmax.state == 16 && one.tmin.state == 16 && one.tmax.state == 1);
  console.pwr();
  console.dispatch_line_("1 49423 0 21600 19300 -1 19700 16 3294 NaN 3295 1mV Idle Normal Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && std::isnan(one.vmin.state) && std::isnan(one.vmax.state) &&
         std::isnan(one.tmin.state) && std::isnan(one.tmax.state));
  console.getpwr(1);
  console.dispatch_line_("49768# -2632# 29300# 43259# Dischg# Normal# Normal# Normal#");
  console.dispatch_line_("3316# 21000# Normal# Normal#");
  console.dispatch_line_("3312# 22000# Normal# Normal#");
  console.dispatch_line_(COMPLETE);
  assert(one.vmin.state == 2 && one.vmax.state == 1 && one.tmin.state == 1 && one.tmax.state == 2);
  console.pwr();
  console.dispatch_line_("1 49423 0 21600 19300 - 19700 0 3294 14 3295 16 Idle Normal Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.vmin.state == 15 && one.vmax.state == 1 && one.tmin.state == 1 && one.tmax.state == 1);
}

void test_alarms_and_slave() {
  Console console;
  Module one(console, 1);
  console.pwr();
  console.dispatch_line_("1 50100 0 21000 19300 19700 3294 3295 Protect High COC Normal 60% "
                         "2026-09-07 00:00:00 Normal Normal - - BOV");
  console.dispatch_line_(COMPLETE);
  assert(one.charge.has_state() && !one.charge.state && one.discharge.state);
  assert(one.errors.state == ((1 << 8) | (1 << 1)));
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Sleep Normal Normal Normal 60% "
                         "2026-09-07 00:00:00 Normal Normal - - Alarm");
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == 1 && !one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle Normal Normal Normal 60% "
                         "2026-09-07 00:00:00 Normal Normal - - SYSERR");
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == (1 << 11) && !one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_(INDEXED);
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == 0 && one.charge.state && one.discharge.state);

  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle Normal COC Normal 60% "
                         "2026-09-07 00:00:00 Normal Normal - - Normal");
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == (1 << 8) && !one.charge.state && one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle Normal COC Normal 60% "
                         "2026-09-07 00:00:00 Normal Normal - - unknown");
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == ((1 << 8) | 1) && !one.charge.state && !one.discharge.state);

  Console slave;
  Module local(slave, 1);
  slave.set_force_slave_mode(true);
  slave.pwr();
  slave.dispatch_line_("Temperature: 0 mC");
  slave.dispatch_line_("Voltage: -");
  slave.dispatch_line_(COMPLETE);
  assert(local.online.has_state() && !local.online.state && !local.charge.has_state());
  slave.pwr();
  slave.dispatch_line_("Voltage: 50000 mV");
  slave.dispatch_line_("Current: 0 mA");
  slave.dispatch_line_("Total Coulomb: 12345 mAh");
  slave.dispatch_line_("Basic Status: Idle");
  slave.dispatch_line_("Volt Status: Normal");
  slave.dispatch_line_("Current Status: Normal");
  slave.dispatch_line_("Tmpr. Status: Normal");
  slave.dispatch_line_("Protect ENA: BOV SC");
  slave.dispatch_line_("System Fault: 0x0000");
  slave.dispatch_line_(COMPLETE);
  assert(local.online.state && local.total_coulomb.state == 12.345f && local.errors.state == 0);
}

void test_unknown_alarm_keeps_responding_module() {
  Console console;
  Module one(console, 1);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle - Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.errors.state == 1 && one.soc.state == 60);
  assert(one.charge.has_state() && !one.charge.state);
  assert(one.discharge.has_state() && !one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle Normal Normal - 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.errors.state == 1 && one.soc.state == 60);
  assert(!one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 - Normal Normal Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.errors.state == 1 && one.soc.state == 60);
  assert(!one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle High COC unknown 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.errors.state == ((1 << 8) | (1 << 1) | 1));
  assert(!one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_("1 50000 0 21000 19300 19700 3294 3295 Idle Normal Mystery Normal 60%");
  console.dispatch_line_(COMPLETE);
  assert(one.errors.state == 1 && !one.charge.state && !one.discharge.state);
  console.pwr();
  console.dispatch_line_(LEGACY);
  console.dispatch_line_(COMPLETE);
  assert(one.online.state && one.errors.state == 0 && one.charge.state && one.discharge.state);
  console.pwr();
  console.dispatch_line_(COMPLETE);
  assert(!one.online.state && std::isnan(one.errors.state) && std::isnan(one.voltage.state) && std::isnan(one.soc.state));
  assert(!one.charge.state && !one.discharge.state);
}

void test_scheduled_cycle() {
  Console console;
  Module one(console, 1), two(console, 2);
  console.set_enable_getpwr(true);
  console.set_command_gap(250);
  console.update();
  console.dispatch_line_("System Volt: 49700 mV");
  console.dispatch_line_(COMPLETE);
  console.dispatch_line_("pylon_debug>");
  assert(!console.fire_timeout("response_capture_timeout"));
  console.dispatch_line_(LEGACY);
  console.dispatch_line_(COMPLETE);
  assert(!one.online.has_state());
  replay_clock += 250;
  assert(console.fire_timeout("command_gap_send"));
  console.dispatch_line_(LEGACY);
  console.dispatch_line_(COMPLETE);
  console.dispatch_line_("pylon_debug>");
  assert(one.online.state && two.online.has_state() && !two.online.state);
  replay_clock += 250;
  assert(console.fire_timeout("command_gap_send"));
  console.dispatch_line_("49700# 0# 20000# 23000# Idle# Normal# Normal# Normal#");
  console.dispatch_line_("3317# 20000# Normal# Normal#");
  console.dispatch_line_(COMPLETE);
  console.dispatch_line_("pylon_debug>");
  assert(one.remaining.state == 23 && one.vmin.state == 1 && std::isnan(two.remaining.state));
  console.stat(1);
  console.dispatch_line_("SOH: N/A");
  console.dispatch_line_("CYCLE Times: 0");
  console.dispatch_line_(COMPLETE);
  assert(std::isnan(one.soh.state) && one.cycles.has_state() && one.cycles.state == 0);
}

void replay_capture(const std::string &path, Console &console) {
  std::ifstream input(path);
  assert(input);
  for (std::string line; std::getline(input, line);) {
    const auto start = line.find_first_not_of(" \t\r");
    const auto end = line.find_last_not_of(" \t\r");
    if (start != std::string::npos && line[start] != '#')
      console.dispatch_line_(line.substr(start, end - start + 1));
  }
}

int main(int argc, char **argv) {
  test_presence_and_info();
  test_index_fallback_and_balance();
  test_pwr_index_bounds_and_invalid_tokens();
  test_alarms_and_slave();
  test_unknown_alarm_keeps_responding_module();
  test_scheduled_cycle();
  if (argc == 2) {
    const std::string captures = argv[1];
    Console console;
    Module one(console, 1), two(console, 2), three(console, 3);
    console.pwr();
    replay_capture(captures + "/US2000C/B67.5.0/pwr.txt", console);
    assert(one.online.state && std::isnan(one.vmin.state) && one.errors.state == 0);
    assert(three.online.state && three.charge.state && three.discharge.state && three.errors.state == 0);
    console.getpwr(1);
    replay_capture(captures + "/US2000C/B67.5.0/getpwr.txt", console);
    assert(one.vmin.state == 1 && one.tmin.state == 11 && one.tmax.state == 6);
    console.pwr();
    replay_capture(captures + "/US5000/B69.26.0.0/pwr.txt", console);
    assert(one.online.state && one.vmin.state == 1 && one.tmax.state == 1 && one.errors.state == 0);
    assert(two.online.state && two.vmin.state == 1 && two.vmax.state == 2 && two.tmin.state == 9 && two.tmax.state == 1);
    assert(!three.online.state && std::isnan(three.errors.state));
    console.bat(1);
    replay_capture(captures + "/US5000/B69.26.0.0/bat-1.txt", console);
    console.bat(2);
    replay_capture(captures + "/US5000/B69.26.0.0/bat-2.txt", console);
    for (const auto *module : {&one, &two}) {
      assert(module->vmin.state == 1 && module->vmax.state == 2 &&
             module->tmin.state == 9 && module->tmax.state == 1);
      const auto vmin = static_cast<unsigned>(module->vmin.state);
      const auto vmax = static_cast<unsigned>(module->vmax.state);
      const auto tmin = static_cast<unsigned>(module->tmin.state);
      const auto tmax = static_cast<unsigned>(module->tmax.state);
      assert(std::fabs(module->bat_voltage[vmin - 1].state - module->vlow.state) < 0.0001f);
      assert(std::fabs(module->bat_voltage[vmax - 1].state - module->vhigh.state) < 0.0001f);
      assert(std::fabs(module->bat_temperature[tmin - 1].state - module->tlow.state) < 0.0001f);
      assert(std::fabs(module->bat_temperature[tmax - 1].state - module->thigh.state) < 0.0001f);
      assert(module->bat_voltage[14].has_state() && !module->bat_voltage[15].has_state());
    }
    std::cout << "US2000C and US5000 captures passed\n";
  }
  std::cout << "Pylontech console regression tests passed\n";
}
