#include "pylontech.h"
#include "esphome/core/log.h"

#include <cctype>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace esphome {
namespace pylontech {

static const char *const TAG = "pylontech";
static const uint8_t ASCII_LF = 0x0A;

static RAMAllocator<char> make_buffer_allocator(PylontechMemoryMode mode) {
  if (mode == PYLONTECH_MEMORY_INTERNAL) {
    return RAMAllocator<char>(RAMAllocator<char>::ALLOC_INTERNAL);
  }
  if (mode == PYLONTECH_MEMORY_PSRAM || mode == PYLONTECH_MEMORY_PSRAM_AGGRESSIVE) {
    return RAMAllocator<char>(RAMAllocator<char>::ALLOC_EXTERNAL);
  }
  return RAMAllocator<char>(RAMAllocator<char>::ALLOC_EXTERNAL | RAMAllocator<char>::ALLOC_INTERNAL);
}

static RAMAllocator<uint8_t> make_byte_allocator(PylontechMemoryMode mode) {
  if (mode == PYLONTECH_MEMORY_INTERNAL) {
    return RAMAllocator<uint8_t>(RAMAllocator<uint8_t>::ALLOC_INTERNAL);
  }
  if (mode == PYLONTECH_MEMORY_PSRAM || mode == PYLONTECH_MEMORY_PSRAM_AGGRESSIVE) {
    return RAMAllocator<uint8_t>(RAMAllocator<uint8_t>::ALLOC_EXTERNAL);
  }
  return RAMAllocator<uint8_t>(RAMAllocator<uint8_t>::ALLOC_EXTERNAL | RAMAllocator<uint8_t>::ALLOC_INTERNAL);
}

PylontechComponent::PylontechComponent(PylontechMemoryMode memory_mode)
    : memory_mode_(memory_mode),
      info_response_buffer_(make_buffer_allocator(memory_mode)),
      info_full_response_buffer_(make_buffer_allocator(memory_mode)),
      getpwr_response_buffer_(make_buffer_allocator(memory_mode)),
      stat_response_buffer_(make_buffer_allocator(memory_mode)),
      bat_response_buffer_(make_buffer_allocator(memory_mode)),
      soh_response_buffer_(make_buffer_allocator(memory_mode)),
      buffer_(RAMAllocator<PylontechBuffer>(
          memory_mode == PYLONTECH_MEMORY_INTERNAL
              ? RAMAllocator<PylontechBuffer>::ALLOC_INTERNAL
              : ((memory_mode == PYLONTECH_MEMORY_PSRAM || memory_mode == PYLONTECH_MEMORY_PSRAM_AGGRESSIVE)
                     ? RAMAllocator<PylontechBuffer>::ALLOC_EXTERNAL
                     : (RAMAllocator<PylontechBuffer>::ALLOC_EXTERNAL | RAMAllocator<PylontechBuffer>::ALLOC_INTERNAL)))),
      rx_staging_buffer_(make_byte_allocator(memory_mode)) {
  this->buffer_.reserve(PYLONTECH_NUM_BUFFERS);
  for (uint8_t i = 0; i < PYLONTECH_NUM_BUFFERS; i++) {
    this->buffer_.emplace_back(make_buffer_allocator(memory_mode));
  }
  this->rx_staging_buffer_.resize(PYLONTECH_DEFAULT_RX_STAGING_BUFFER_SIZE);
}

const char *PylontechComponent::memory_mode_to_string_() const {
  switch (this->memory_mode_) {
    case PYLONTECH_MEMORY_INTERNAL:
      return "internal";
    case PYLONTECH_MEMORY_AUTO:
      return "auto";
    case PYLONTECH_MEMORY_PSRAM:
      return "psram";
    case PYLONTECH_MEMORY_PSRAM_AGGRESSIVE:
      return "psram_aggressive";
    default:
      return "unknown";
  }
}

static bool deadline_pending(uint32_t now, uint32_t deadline) {
  return deadline != 0 && static_cast<int32_t>(deadline - now) > 0;
}

static uint32_t fnv1a_hash(const std::string &value) {
  uint32_t hash = 2166136261u;
  for (unsigned char c : value) {
    hash ^= c;
    hash *= 16777619u;
  }
  return hash == 0 ? 1 : hash;
}

static void format_ascii_hex(const std::string &value, char *out, size_t out_size) {
  if (out == nullptr || out_size == 0) {
    return;
  }
  size_t offset = 0;
  out[0] = '\0';
  for (unsigned char c : value) {
    if (offset + 4 >= out_size) {
      break;
    }
    offset += std::snprintf(out + offset, out_size - offset, "%02X ", c);
  }
  if (offset > 0 && offset < out_size) {
    out[offset - 1] = '\0';
  }
}

static void publish_text_if_changed(text_sensor::TextSensor *sensor, const std::string &value) {
  if (sensor != nullptr && sensor->state != value) {
    sensor->publish_state(value);
  }
}

static void publish_sensor_value(sensor::Sensor *sensor, float value, bool only_changes) {
  if (sensor == nullptr) {
    return;
  }
  if (only_changes && sensor->has_state() &&
      ((std::isnan(sensor->state) && std::isnan(value)) || sensor->state == value)) {
    return;
  }
  sensor->publish_state(value);
}

static bool equals_ignore_case(const std::string &value, const char *expected) {
  size_t index = 0;
  for (; index < value.size() && expected[index] != '\0'; index++) {
    if (std::tolower(static_cast<unsigned char>(value[index])) !=
        std::tolower(static_cast<unsigned char>(expected[index]))) {
      return false;
    }
  }
  return index == value.size() && expected[index] == '\0';
}

static void publish_binary_if_changed(binary_sensor::BinarySensor *sensor, bool value) {
  if (sensor != nullptr && (!sensor->has_state() || sensor->state != value))
    sensor->publish_state(value);
}

static bool read_console_int(const char *text, int &value) {
  char *end = nullptr;
  errno = 0;
  const long parsed = std::strtol(text, &end, 10);
  if (end == text || errno == ERANGE || parsed < INT_MIN || parsed > INT_MAX)
    return false;
  while (std::isspace(static_cast<unsigned char>(*end)))
    ++end;
  if (*end != '\0' && !(*end == '%' && end[1] == '\0') &&
      !equals_ignore_case(end, "mA") && !equals_ignore_case(end, "mAh") &&
      !equals_ignore_case(end, "mV") && !equals_ignore_case(end, "mC") && !equals_ignore_case(end, "s"))
    return false;
  value = static_cast<int>(parsed);
  return true;
}

static float console_number(const std::string &text) {
  int value;
  return read_console_int(text.c_str(), value) ? static_cast<float>(value) : NAN;
}

static bool contains_ignore_case(const std::string &value, const char *needle) {
  const size_t needle_length = std::strlen(needle);
  if (needle_length == 0 || needle_length > value.size()) {
    return false;
  }
  for (size_t offset = 0; offset + needle_length <= value.size(); offset++) {
    size_t index = 0;
    while (index < needle_length &&
           std::tolower(static_cast<unsigned char>(value[offset + index])) ==
               std::tolower(static_cast<unsigned char>(needle[index]))) {
      index++;
    }
    if (index == needle_length) {
      return true;
    }
  }
  return false;
}

static bool contains_token_ignore_case(const std::string &value, const char *token) {
  const size_t token_length = std::strlen(token);
  if (token_length == 0 || token_length > value.size())
    return false;
  for (size_t offset = 0; offset + token_length <= value.size(); offset++) {
    const bool left_boundary = offset == 0 || !std::isalnum(static_cast<unsigned char>(value[offset - 1]));
    const bool right_boundary = offset + token_length == value.size() ||
                                !std::isalnum(static_cast<unsigned char>(value[offset + token_length]));
    if (!left_boundary || !right_boundary)
      continue;
    size_t index = 0;
    while (index < token_length &&
           std::tolower(static_cast<unsigned char>(value[offset + index])) ==
               std::tolower(static_cast<unsigned char>(token[index]))) {
      index++;
    }
    if (index == token_length)
      return true;
  }
  return false;
}

static bool ends_with_ignore_case(const std::string &value, const char *suffix) {
  const size_t suffix_length = std::strlen(suffix);
  if (suffix_length > value.size())
    return false;
  const size_t offset = value.size() - suffix_length;
  for (size_t index = 0; index < suffix_length; index++) {
    if (std::tolower(static_cast<unsigned char>(value[offset + index])) !=
        std::tolower(static_cast<unsigned char>(suffix[index]))) {
      return false;
    }
  }
  return true;
}

static bool state_is_normal(const std::string &state) {
  return state.empty() || state == "-" || equals_ignore_case(state, "n/a") ||
         equals_ignore_case(state, "normal") || equals_ignore_case(state, "ok") ||
         equals_ignore_case(state, "off") || equals_ignore_case(state, "none") ||
         equals_ignore_case(state, "full") || equals_ignore_case(state, "coulfull") || state == "0" ||
         (state.size() > 2 && state[0] == '0' && (state[1] == 'x' || state[1] == 'X') &&
          state.find_first_not_of('0', 2) == std::string::npos);
}

static bool state_identifies_alarm(const std::string &state) {
  return equals_ignore_case(state, "ALM") || contains_ignore_case(state, "alarm") ||
         contains_ignore_case(state, "protect") ||
         contains_ignore_case(state, "fault") || contains_ignore_case(state, "error") ||
         contains_ignore_case(state, "warn") || contains_ignore_case(state, "abnormal");
}

static bool alarm_status_available(const std::string &state) {
  return !state.empty() && state != "-" && !equals_ignore_case(state, "n/a") &&
         !equals_ignore_case(state, "unknown");
}

static bool state_reports_nonzero_mask(const std::string &state) {
  if (state.size() < 3 || state[0] != '0' || (state[1] != 'x' && state[1] != 'X'))
    return false;
  char *end = nullptr;
  const auto value = std::strtoul(state.c_str() + 2, &end, 16);
  return value != 0 && (*end == '\0' || std::isspace(static_cast<unsigned char>(*end)));
}

static bool state_is_high(const std::string &state) {
  return equals_ignore_case(state, "high") || contains_ignore_case(state, "over") ||
         ends_with_ignore_case(state, "OV") || ends_with_ignore_case(state, "HV") ||
         ends_with_ignore_case(state, "OT") || ends_with_ignore_case(state, "HT");
}

static bool state_is_low(const std::string &state) {
  return equals_ignore_case(state, "low") || contains_ignore_case(state, "under") ||
         ends_with_ignore_case(state, "UV") || ends_with_ignore_case(state, "LV") ||
         ends_with_ignore_case(state, "UT") || ends_with_ignore_case(state, "LT");
}

static int operating_direction(const PylontechPowerLine &line) {
  if (contains_ignore_case(line.current_state, "doc") || contains_ignore_case(line.current_state, "dischg") ||
      contains_ignore_case(line.current_state, "discharge") || equals_ignore_case(line.base_state, "dischg")) {
    return -1;
  }
  if (contains_ignore_case(line.current_state, "coc") || contains_ignore_case(line.current_state, "charge") ||
      equals_ignore_case(line.base_state, "charge")) {
    return 1;
  }
  if (line.current_ma > 50) {
    return 1;
  }
  if (line.current_ma < -50) {
    return -1;
  }
  return 0;
}

static uint16_t explicit_error_bits(const std::string &state) {
  uint16_t errors = 0;
  if (contains_token_ignore_case(state, "BOV") || contains_token_ignore_case(state, "BHV") ||
      contains_token_ignore_case(state, "POV") || contains_token_ignore_case(state, "PHV"))
    errors |= 1U << 1;
  if (contains_token_ignore_case(state, "BLV") || contains_token_ignore_case(state, "BUV") ||
      contains_token_ignore_case(state, "PLV") || contains_token_ignore_case(state, "PUV"))
    errors |= 1U << 2;
  if (contains_token_ignore_case(state, "BOT") || contains_token_ignore_case(state, "BHT") ||
      contains_token_ignore_case(state, "POT") || contains_token_ignore_case(state, "PHT") ||
      contains_token_ignore_case(state, "DBOT") || contains_token_ignore_case(state, "DBHT") ||
      contains_token_ignore_case(state, "DOT") || contains_token_ignore_case(state, "DHT"))
    errors |= 1U << 3;
  if (contains_token_ignore_case(state, "BLT") || contains_token_ignore_case(state, "BUT") ||
      contains_token_ignore_case(state, "PLT") || contains_token_ignore_case(state, "PUT") ||
      contains_token_ignore_case(state, "DBLT") || contains_token_ignore_case(state, "DBUT") ||
      contains_token_ignore_case(state, "DLT") || contains_token_ignore_case(state, "DUT"))
    errors |= 1U << 4;
  if (contains_token_ignore_case(state, "CBOT") || contains_token_ignore_case(state, "CBHT") ||
      contains_token_ignore_case(state, "COT") || contains_token_ignore_case(state, "CHT"))
    errors |= 1U << 5;
  if (contains_token_ignore_case(state, "CBLT") || contains_token_ignore_case(state, "CBUT") ||
      contains_token_ignore_case(state, "CLT") || contains_token_ignore_case(state, "CUT"))
    errors |= 1U << 6;
  if (contains_token_ignore_case(state, "DOC") || contains_token_ignore_case(state, "DOC2") ||
      contains_token_ignore_case(state, "DOCA"))
    errors |= 1U << 7;
  if (contains_token_ignore_case(state, "COC") || contains_token_ignore_case(state, "COC2") ||
      contains_token_ignore_case(state, "COCA"))
    errors |= 1U << 8;
  if (contains_token_ignore_case(state, "SC") || contains_ignore_case(state, "short circuit"))
    errors |= 1U << 10;
  if (contains_token_ignore_case(state, "BMIC") || contains_token_ignore_case(state, "MOSFAIL") ||
      contains_token_ignore_case(state, "SYSERR") || contains_ignore_case(state, "internal"))
    errors |= 1U << 11;
  if (contains_ignore_case(state, "imbalance") || contains_ignore_case(state, "cell diff"))
    errors |= 1U << 12;
  return errors;
}

static uint16_t errors_from_power_line(const PylontechPowerLine &line, bool &unclassified_alarm_status) {
  static const uint16_t GENERAL_ALARM = 1U << 0;
  static const uint16_t HIGH_VOLTAGE = 1U << 1;
  static const uint16_t LOW_VOLTAGE = 1U << 2;
  static const uint16_t HIGH_TEMPERATURE = 1U << 3;
  static const uint16_t LOW_TEMPERATURE = 1U << 4;
  static const uint16_t HIGH_CHARGE_TEMPERATURE = 1U << 5;
  static const uint16_t LOW_CHARGE_TEMPERATURE = 1U << 6;
  static const uint16_t HIGH_DISCHARGE_CURRENT = 1U << 7;
  static const uint16_t HIGH_CHARGE_CURRENT = 1U << 8;
  static const uint16_t SHORT_CIRCUIT = 1U << 10;
  static const uint16_t CELL_IMBALANCE = 1U << 12;

  uint16_t errors = 0;
  unclassified_alarm_status = false;
  const std::string *voltage_states[] = {&line.voltage_state, &line.battery_voltage_state};
  for (const auto *state : voltage_states) {
    if (state_is_normal(*state))
      continue;
    const uint16_t explicit_errors = explicit_error_bits(*state);
    errors |= explicit_errors;
    if (explicit_errors != 0)
      continue;
    if (contains_ignore_case(*state, "imbalance") || contains_ignore_case(*state, "diff"))
      errors |= CELL_IMBALANCE;
    else if (state_is_high(*state))
      errors |= HIGH_VOLTAGE;
    else if (state_is_low(*state))
      errors |= LOW_VOLTAGE;
    else if (state_identifies_alarm(*state))
      errors |= GENERAL_ALARM;
    else
      unclassified_alarm_status = true;
  }

  const int direction = operating_direction(line);
  if (!state_is_normal(line.current_state)) {
    const uint16_t explicit_errors = explicit_error_bits(line.current_state);
    errors |= explicit_errors;
    if (explicit_errors == 0) {
      if (equals_ignore_case(line.current_state, "sc") || contains_ignore_case(line.current_state, "short"))
        errors |= SHORT_CIRCUIT;
      else if (state_is_high(line.current_state) && direction > 0)
        errors |= HIGH_CHARGE_CURRENT;
      else if (state_is_high(line.current_state) && direction < 0)
        errors |= HIGH_DISCHARGE_CURRENT;
      else if (state_identifies_alarm(line.current_state) || state_is_high(line.current_state))
        errors |= GENERAL_ALARM;
      else
        unclassified_alarm_status = true;
    }
  }

  const std::string *temperature_states[] = {&line.temperature_state, &line.battery_temperature_state,
                                             &line.mos_state};
  for (const auto *state : temperature_states) {
    if (state_is_normal(*state))
      continue;
    const uint16_t explicit_errors = explicit_error_bits(*state);
    errors |= explicit_errors;
    if (explicit_errors != 0)
      continue;
    if (state_is_high(*state))
      errors |= direction > 0 ? HIGH_CHARGE_TEMPERATURE : HIGH_TEMPERATURE;
    else if (state_is_low(*state))
      errors |= direction > 0 ? LOW_CHARGE_TEMPERATURE : LOW_TEMPERATURE;
    else if (state_identifies_alarm(*state))
      errors |= GENERAL_ALARM;
    else
      unclassified_alarm_status = true;
  }

  const uint16_t base_errors = explicit_error_bits(line.base_state);
  errors |= base_errors;
  if (!state_is_normal(line.system_alarm_state)) {
    const uint16_t explicit_errors = explicit_error_bits(line.system_alarm_state);
    errors |= explicit_errors;
    if (explicit_errors == 0) {
      if (state_identifies_alarm(line.system_alarm_state) || state_reports_nonzero_mask(line.system_alarm_state) ||
          state_is_high(line.system_alarm_state) || state_is_low(line.system_alarm_state))
        errors |= GENERAL_ALARM;
      else
        unclassified_alarm_status = true;
    }
  }
  if (errors == 0 && state_identifies_alarm(line.base_state))
    errors |= GENERAL_ALARM;
  return errors;
}

void PylontechComponent::write_console_command_(const char *command) {
  if (command == nullptr || command[0] == '\0') {
    return;
  }
  if (this->is_slave_mode() && std::strcmp(command, "pwrsys") == 0) {
    ESP_LOGV(TAG, "Suppressing unsupported pwrsys command in slave mode; using pwr instead");
    command = "pwr";
    if (this->response_capture_command_ == "pwrsys") {
      this->response_capture_command_ = "pwr";
    }
    this->pending_pwr_after_pwrsys_ = false;
  }
  const uint32_t now = millis();
  if (deadline_pending(now, this->command_gap_until_ms_)) {
    this->pending_tx_command_ = command;
    this->pending_tx_command_active_ = true;
    this->diagnostic_tx_deferred_count_++;
    this->publish_sensor_if_changed(this->tx_deferred_count_sensor_, this->diagnostic_tx_deferred_count_);
    const uint32_t delay = this->command_gap_until_ms_ - now;
    this->cancel_timeout("command_gap_send");
    this->set_timeout("command_gap_send", delay, [this]() {
      if (!this->pending_tx_command_active_) {
        return;
      }
      std::string command = this->pending_tx_command_;
      this->pending_tx_command_.clear();
      this->pending_tx_command_active_ = false;
      this->perform_write_console_command_(command);
    });
    ESP_LOGV(TAG, "TX deferred by command gap: command='%s' delay=%ums", command, delay);
    return;
  }
  this->perform_write_console_command_(command);
}

void PylontechComponent::perform_write_console_command_(const std::string &command) {
  if (command.empty()) {
    return;
  }
  this->expected_command_echo_ = command;
  this->received_command_echo_.clear();
  this->command_echo_seen_ = false;
  this->command_at_seen_ = false;
  if (this->response_capture_command_ == command) {
    this->set_timeout("response_capture_timeout", 3000, [this]() { this->clear_response_capture_("timeout"); });
  }
  char tx[40];
  std::snprintf(tx, sizeof(tx), "%s\n", command.c_str());
  ESP_LOGD(TAG, "TX command='%s' len=%u", command.c_str(), static_cast<unsigned>(std::strlen(tx)));
  this->write_str(tx);
  this->command_gap_until_ms_ = millis() + this->command_gap_ms_;
}

void PylontechComponent::defer_until_prompt_(std::function<void()> callback) {
  this->pending_prompt_callback_ = std::move(callback);
  this->waiting_for_prompt_ = true;
  this->cancel_timeout("command_prompt_fallback");
  this->set_timeout("command_prompt_fallback", 750, [this]() {
    ESP_LOGV(TAG, "Console prompt not observed; continuing after fallback delay");
    this->run_prompt_callback_();
  });
}

void PylontechComponent::run_prompt_callback_() {
  if (!this->waiting_for_prompt_) {
    return;
  }
  this->cancel_timeout("command_prompt_fallback");
  this->waiting_for_prompt_ = false;
  this->expected_command_echo_.clear();
  this->received_command_echo_.clear();
  auto callback = std::move(this->pending_prompt_callback_);
  this->pending_prompt_callback_ = nullptr;
  if (callback) {
    callback();
  }
}

void PylontechComponent::start_timeout_cooldown_() {
  this->command_cooldown_until_ms_ = millis() + 1000;
  this->cancel_timeout("command_timeout_cooldown");
  this->set_timeout("command_timeout_cooldown", 1000, [this]() {
    this->command_cooldown_until_ms_ = 0;
    this->process_pending_requests_();
  });
}

bool PylontechComponent::process_console_control_line_(const std::string &line) {
  size_t first = line.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return true;
  }
  size_t last = line.find_last_not_of(" \t\r\n");
  std::string cleaned = line.substr(first, last - first + 1);
  if (cleaned == "@") {
    this->command_at_seen_ = true;
    return true;
  }

  std::string candidate = cleaned;
  size_t prompt_separator = cleaned.rfind('>');
  bool has_prompt_prefix = prompt_separator != std::string::npos &&
                           (cleaned.find("pylon") != std::string::npos || cleaned.find("PYLON") != std::string::npos);
  if (has_prompt_prefix) {
    candidate = cleaned.substr(prompt_separator + 1);
    size_t command_first = candidate.find_first_not_of(" \t");
    candidate = command_first == std::string::npos ? std::string() : candidate.substr(command_first);
  }

  if (!this->expected_command_echo_.empty() && candidate == this->expected_command_echo_) {
    this->received_command_echo_ = candidate;
    this->command_echo_seen_ = true;
    ESP_LOGV(TAG, "Console echo confirmed: %s", candidate.c_str());
    return true;
  }

  if (has_prompt_prefix && candidate.empty()) {
    ESP_LOGV(TAG, "Console prompt received");
    this->run_prompt_callback_();
    return true;
  }
  return false;
}

void PylontechBattery::publish_sensor_if_changed(sensor::Sensor *sensor, float value) const {
  publish_sensor_value(sensor, value, this->publish_only_changes_);
}

void PylontechComponent::publish_sensor_if_changed(sensor::Sensor *sensor, float value) const {
  publish_sensor_value(sensor, value, this->publish_only_changes_);
}

void PylontechComponent::publish_diagnostic_label_(text_sensor::TextSensor *sensor, const char *command,
                                                    uint8_t address) const {
  if (sensor == nullptr || command == nullptr) {
    return;
  }
  char label[24];
  if (address > 0) {
    std::snprintf(label, sizeof(label), "%s %u", command, address);
  } else {
    std::snprintf(label, sizeof(label), "%s", command);
  }
  publish_text_if_changed(sensor, label);
}

void PylontechComponent::begin_diagnostic_command_(const char *command, uint8_t address) {
  if (!this->diagnostics_enabled_) {
    return;
  }
  this->diagnostic_active_command_ = command;
  this->diagnostic_active_address_ = address;
  this->diagnostic_command_started_ms_ = millis();
}

void PylontechComponent::complete_diagnostic_command_(const char *command, uint8_t address) {
  if (!this->diagnostics_enabled_) {
    return;
  }
  this->publish_diagnostic_label_(this->last_command_text_sensor_, command, address);
  if (this->diagnostic_active_command_ != nullptr) {
    this->publish_sensor_if_changed(this->response_time_sensor_, millis() - this->diagnostic_command_started_ms_);
  }
  this->diagnostic_active_command_ = nullptr;
  this->diagnostic_active_address_ = 0;
  this->diagnostic_consecutive_failures_ = 0;
  this->publish_sensor_if_changed(this->consecutive_failures_sensor_, 0);
  publish_binary_if_changed(this->protocol_online_binary_sensor_, true);
}

void PylontechComponent::timeout_diagnostic_command_() {
  if (!this->diagnostics_enabled_ || this->diagnostic_active_command_ == nullptr) {
    return;
  }
  char error[40];
  if (this->diagnostic_active_address_ > 0) {
    std::snprintf(error, sizeof(error), "Timeout: %s %u", this->diagnostic_active_command_,
                  this->diagnostic_active_address_);
  } else {
    std::snprintf(error, sizeof(error), "Timeout: %s", this->diagnostic_active_command_);
  }
  publish_text_if_changed(this->last_error_text_sensor_, error);
  this->diagnostic_timeout_count_++;
  this->diagnostic_consecutive_failures_++;
  this->publish_sensor_if_changed(this->timeout_count_sensor_, this->diagnostic_timeout_count_);
  this->publish_sensor_if_changed(this->consecutive_failures_sensor_, this->diagnostic_consecutive_failures_);
  if (this->diagnostic_consecutive_failures_ >= 3)
    publish_binary_if_changed(this->protocol_online_binary_sensor_, false);
  this->diagnostic_active_command_ = nullptr;
  this->diagnostic_active_address_ = 0;
}

void PylontechComponent::fail_diagnostic_command_(const char *error) {
  if (!this->diagnostics_enabled_) {
    return;
  }
  publish_text_if_changed(this->last_error_text_sensor_, error);
  this->diagnostic_consecutive_failures_++;
  this->publish_sensor_if_changed(this->consecutive_failures_sensor_, this->diagnostic_consecutive_failures_);
  if (this->diagnostic_consecutive_failures_ >= 3)
    publish_binary_if_changed(this->protocol_online_binary_sensor_, false);
  this->diagnostic_active_command_ = nullptr;
  this->diagnostic_active_address_ = 0;
}

void PylontechComponent::update_uart_queue_diagnostics_() {
  if (this->uart_queue_high_watermark_sensor_ == nullptr) {
    return;
  }
  uint8_t depth = (this->buffer_index_write_ + PYLONTECH_NUM_BUFFERS - this->buffer_index_read_) %
                  PYLONTECH_NUM_BUFFERS;
  if (depth > this->diagnostic_uart_queue_high_watermark_) {
    this->diagnostic_uart_queue_high_watermark_ = depth;
    this->publish_sensor_if_changed(this->uart_queue_high_watermark_sensor_, depth);
  }
}

void PylontechComponent::publish_rx_staging_used_() {
  this->publish_sensor_if_changed(this->rx_staging_buffer_used_sensor_, this->rx_staging_count_);
}

void PylontechComponent::publish_memory_diagnostics_() {
  size_t total_capacity = this->rx_staging_buffer_.capacity();
  total_capacity += this->info_response_buffer_.capacity();
  total_capacity += this->info_full_response_buffer_.capacity();
  total_capacity += this->getpwr_response_buffer_.capacity();
  total_capacity += this->stat_response_buffer_.capacity();
  total_capacity += this->bat_response_buffer_.capacity();
  total_capacity += this->soh_response_buffer_.capacity();
  for (const auto &buffer : this->buffer_) {
    total_capacity += buffer.capacity();
  }

  const bool strict_external = this->memory_mode_ == PYLONTECH_MEMORY_PSRAM ||
                               this->memory_mode_ == PYLONTECH_MEMORY_PSRAM_AGGRESSIVE;
  this->publish_sensor_if_changed(this->buffer_psram_capacity_sensor_, strict_external ? total_capacity : 0);
  this->publish_sensor_if_changed(this->buffer_internal_capacity_sensor_, strict_external ? 0 : total_capacity);
  this->publish_sensor_if_changed(this->buffer_total_capacity_sensor_, total_capacity);
  publish_text_if_changed(this->memory_mode_text_sensor_, this->memory_mode_to_string_());
}

void PylontechComponent::publish_system_status_from_power_state_(const std::string &state) {
  if (state.empty()) {
    return;
  }
  std::string normalized = state;
  std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  if (normalized.find("dischg") != std::string::npos || normalized.find("discharge") != std::string::npos) {
    publish_text_if_changed(this->system_status_text_sensor_, "discharging");
  } else if (normalized.find("charge") != std::string::npos) {
    publish_text_if_changed(this->system_status_text_sensor_, "charging");
  } else if (normalized.find("idle") != std::string::npos) {
    publish_text_if_changed(this->system_status_text_sensor_, "idle");
  } else {
    publish_text_if_changed(this->system_status_text_sensor_, state);
  }
}

void PylontechComponent::reserve_aggressive_buffers_() {
  if (this->memory_mode_ != PYLONTECH_MEMORY_PSRAM_AGGRESSIVE) {
    return;
  }
  this->info_response_buffer_.reserve(PYLONTECH_MAX_LINE_LENGTH);
  this->info_full_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  this->getpwr_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  this->stat_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  this->bat_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  this->soh_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  for (auto &buffer : this->buffer_) {
    buffer.reserve(PYLONTECH_MAX_LINE_LENGTH);
  }
}

bool PylontechComponent::push_rx_staging_byte_(uint8_t data) {
  if (this->rx_staging_buffer_.empty()) {
    return false;
  }
  if (this->rx_staging_count_ >= this->rx_staging_buffer_size_) {
    this->diagnostic_rx_staging_buffer_overflow_count_++;
    this->publish_sensor_if_changed(this->rx_staging_buffer_overflow_count_sensor_,
                                    this->diagnostic_rx_staging_buffer_overflow_count_);
    return false;
  }
  this->rx_staging_buffer_[this->rx_staging_write_] = data;
  this->rx_staging_write_ = (this->rx_staging_write_ + 1) % this->rx_staging_buffer_size_;
  this->rx_staging_count_++;
  if (this->rx_staging_count_ > this->diagnostic_rx_staging_buffer_high_watermark_) {
    this->diagnostic_rx_staging_buffer_high_watermark_ = this->rx_staging_count_;
    this->publish_sensor_if_changed(this->rx_staging_buffer_high_watermark_sensor_, this->rx_staging_count_);
  }
  return true;
}

bool PylontechComponent::peek_rx_staging_byte_(uint8_t *data) const {
  if (data == nullptr || this->rx_staging_count_ == 0 || this->rx_staging_buffer_.empty()) {
    return false;
  }
  *data = this->rx_staging_buffer_[this->rx_staging_read_];
  return true;
}

bool PylontechComponent::pop_rx_staging_byte_(uint8_t *data) {
  if (!this->peek_rx_staging_byte_(data)) {
    return false;
  }
  this->rx_staging_read_ = (this->rx_staging_read_ + 1) % this->rx_staging_buffer_size_;
  this->rx_staging_count_--;
  return true;
}

bool PylontechComponent::line_queue_has_free_slot_() const {
  return ((this->buffer_index_write_ + 1) % PYLONTECH_NUM_BUFFERS) != this->buffer_index_read_;
}

bool PylontechComponent::finalize_current_line_() {
  if (!this->line_queue_has_free_slot_()) {
    if (this->diagnostics_enabled_ && !this->uart_queue_full_latched_) {
      this->uart_queue_full_latched_ = true;
      this->diagnostic_uart_queue_full_count_++;
      this->publish_sensor_if_changed(this->uart_queue_full_count_sensor_, this->diagnostic_uart_queue_full_count_);
    }
    return false;
  }
  ESP_LOGVV(TAG, "RX line buffered (%u bytes): %s",
            static_cast<unsigned>(this->buffer_[this->buffer_index_write_].length()),
            this->buffer_[this->buffer_index_write_].c_str());
  this->buffer_index_write_ = (this->buffer_index_write_ + 1) % PYLONTECH_NUM_BUFFERS;
  this->buffer_[this->buffer_index_write_].clear();
  this->uart_queue_full_latched_ = false;
  this->update_uart_queue_diagnostics_();
  return true;
}

uint16_t PylontechComponent::drain_rx_staging_() {
  uint16_t processed = 0;
  uint8_t data;
  while (processed < PYLONTECH_MAX_BYTES_PER_LOOP && this->peek_rx_staging_byte_(&data)) {
    if (this->active_info_address_ != 0) {
      this->pop_rx_staging_byte_(&data);
      this->process_info_byte_(data);
      processed++;
      continue;
    }

    const bool prompt_terminator = this->waiting_for_prompt_ && data == '>';
    const bool line_terminator = data == ASCII_LF || prompt_terminator;
    if ((line_terminator || this->buffer_[this->buffer_index_write_].length() >= PYLONTECH_MAX_LINE_LENGTH) &&
        !this->line_queue_has_free_slot_()) {
      break;
    }

    this->pop_rx_staging_byte_(&data);
    this->buffer_[this->buffer_index_write_] += static_cast<char>(data);
    processed++;

    if (line_terminator || this->buffer_[this->buffer_index_write_].length() >= PYLONTECH_MAX_LINE_LENGTH) {
      this->finalize_current_line_();
    }
  }
  this->publish_rx_staging_used_();
  return processed;
}

void PylontechComponent::reset_pwr_aggregates_() {
  this->pwr_aggregate_count_ = 0;
  this->pwr_temperature_sum_mc_ = 0;
}

void PylontechComponent::update_pwr_aggregates_(const PylontechPowerLine &line) {
  if (this->pwr_aggregate_count_ == 0) {
    this->pwr_voltage_min_mv_ = this->pwr_voltage_max_mv_ = line.voltage_mv;
    this->pwr_current_min_ma_ = this->pwr_current_max_ma_ = line.current_ma;
    this->pwr_soc_min_ = this->pwr_soc_max_ = line.soc_percent;
    this->pwr_temperature_min_mc_ = this->pwr_temperature_max_mc_ = line.temperature_mc;
    this->pwr_temperature_min_battery_ = this->pwr_temperature_max_battery_ = line.battery_address;
    this->pwr_voltage_min_battery_ = this->pwr_voltage_max_battery_ = line.battery_address;
    this->pwr_current_min_battery_ = this->pwr_current_max_battery_ = line.battery_address;
    this->pwr_soc_min_battery_ = this->pwr_soc_max_battery_ = line.battery_address;
  } else {
    if (line.voltage_mv < this->pwr_voltage_min_mv_) { this->pwr_voltage_min_mv_ = line.voltage_mv; this->pwr_voltage_min_battery_ = line.battery_address; }
    if (line.voltage_mv > this->pwr_voltage_max_mv_) { this->pwr_voltage_max_mv_ = line.voltage_mv; this->pwr_voltage_max_battery_ = line.battery_address; }
    if (line.current_ma < this->pwr_current_min_ma_) { this->pwr_current_min_ma_ = line.current_ma; this->pwr_current_min_battery_ = line.battery_address; }
    if (line.current_ma > this->pwr_current_max_ma_) { this->pwr_current_max_ma_ = line.current_ma; this->pwr_current_max_battery_ = line.battery_address; }
    if (line.soc_percent < this->pwr_soc_min_) { this->pwr_soc_min_ = line.soc_percent; this->pwr_soc_min_battery_ = line.battery_address; }
    if (line.soc_percent > this->pwr_soc_max_) { this->pwr_soc_max_ = line.soc_percent; this->pwr_soc_max_battery_ = line.battery_address; }
    if (line.temperature_mc < this->pwr_temperature_min_mc_) {
      this->pwr_temperature_min_mc_ = line.temperature_mc;
      this->pwr_temperature_min_battery_ = line.battery_address;
    }
    if (line.temperature_mc > this->pwr_temperature_max_mc_) {
      this->pwr_temperature_max_mc_ = line.temperature_mc;
      this->pwr_temperature_max_battery_ = line.battery_address;
    }
  }
  this->pwr_temperature_sum_mc_ += line.temperature_mc;
  this->pwr_aggregate_count_++;
}

void PylontechComponent::publish_pwr_aggregates_() {
  if (this->pwr_aggregate_count_ == 0)
    return;
  this->publish_sensor_if_changed(this->pack_voltage_delta_sensor_,
                                  (this->pwr_voltage_max_mv_ - this->pwr_voltage_min_mv_) / 1000.0f);
  this->publish_sensor_if_changed(this->pack_current_delta_sensor_,
                                  (this->pwr_current_max_ma_ - this->pwr_current_min_ma_) / 1000.0f);
  this->publish_sensor_if_changed(this->pack_soc_delta_sensor_, this->pwr_soc_max_ - this->pwr_soc_min_);
  this->publish_sensor_if_changed(this->pack_voltage_min_battery_sensor_, this->pwr_voltage_min_battery_);
  this->publish_sensor_if_changed(this->pack_voltage_max_battery_sensor_, this->pwr_voltage_max_battery_);
  this->publish_sensor_if_changed(this->pack_current_min_battery_sensor_, this->pwr_current_min_battery_);
  this->publish_sensor_if_changed(this->pack_current_max_battery_sensor_, this->pwr_current_max_battery_);
  this->publish_sensor_if_changed(this->pack_soc_min_battery_sensor_, this->pwr_soc_min_battery_);
  this->publish_sensor_if_changed(this->pack_soc_max_battery_sensor_, this->pwr_soc_max_battery_);
  this->publish_sensor_if_changed(this->pack_temperature_min_sensor_, this->pwr_temperature_min_mc_ / 1000.0f);
  this->publish_sensor_if_changed(this->pack_temperature_max_sensor_, this->pwr_temperature_max_mc_ / 1000.0f);
  this->publish_sensor_if_changed(this->pack_temperature_average_sensor_,
                                  this->pwr_temperature_sum_mc_ / (1000.0f * this->pwr_aggregate_count_));
  this->publish_sensor_if_changed(this->pack_temperature_delta_sensor_,
                                  (this->pwr_temperature_max_mc_ - this->pwr_temperature_min_mc_) / 1000.0f);
  this->publish_sensor_if_changed(this->pack_temperature_min_battery_sensor_, this->pwr_temperature_min_battery_);
  this->publish_sensor_if_changed(this->pack_temperature_max_battery_sensor_, this->pwr_temperature_max_battery_);
}

void PylontechComponent::update_system_derived_() {
  if (std::isnan(this->latest_system_voltage_v_) || std::isnan(this->latest_system_current_a_) ||
      std::isnan(this->latest_system_rc_ah_) || std::isnan(this->latest_system_fcc_ah_))
    return;
  const uint32_t now = millis();
  if (std::isnan(this->filtered_system_current_a_)) {
    this->filtered_system_current_a_ = this->latest_system_current_a_;
  } else {
    const uint32_t elapsed = now - this->filtered_system_current_ms_;
    const float alpha = this->time_estimation_smoothing_ms_ == 0
                            ? 1.0f
                            : std::min(1.0f, elapsed / static_cast<float>(this->time_estimation_smoothing_ms_));
    this->filtered_system_current_a_ += alpha * (this->latest_system_current_a_ - this->filtered_system_current_a_);
  }
  this->filtered_system_current_ms_ = now;
  const float missing_ah = std::max(0.0f, this->latest_system_fcc_ah_ - this->latest_system_rc_ah_);
  this->publish_sensor_if_changed(this->system_power_sensor_,
                                  this->latest_system_voltage_v_ * this->latest_system_current_a_);
  this->publish_sensor_if_changed(this->system_missing_capacity_sensor_, missing_ah);
  this->publish_sensor_if_changed(this->system_remaining_energy_sensor_,
                                  this->latest_system_voltage_v_ * this->latest_system_rc_ah_);
  this->publish_sensor_if_changed(this->system_missing_energy_sensor_, this->latest_system_voltage_v_ * missing_ah);
  const float charge_seconds = this->filtered_system_current_a_ >= this->time_estimation_min_current_a_
                                   ? (missing_ah / this->filtered_system_current_a_) * 3600.0f
                                   : 0.0f;
  const float discharge_seconds = this->filtered_system_current_a_ <= -this->time_estimation_min_current_a_
                                      ? (this->latest_system_rc_ah_ / -this->filtered_system_current_a_) * 3600.0f
                                      : 0.0f;
  this->publish_sensor_if_changed(this->system_charge_time_seconds_sensor_, charge_seconds);
  this->publish_sensor_if_changed(this->system_discharge_time_seconds_sensor_, discharge_seconds);
}

void PylontechBattery::dump_config() {
  ESP_LOGCONFIG(TAG, "  Battery listener address: %u", this->address_);
  LOG_SENSOR("    ", "Voltage", this->voltage_sensor_);
  LOG_SENSOR("    ", "Current", this->current_sensor_);
  LOG_SENSOR("    ", "Temperature", this->temperature_sensor_);
  LOG_SENSOR("    ", "Coulomb", this->soc_sensor_);
  LOG_SENSOR("    ", "Battery capacity", this->battery_capacity_sensor_);
  LOG_SENSOR("    ", "Power", this->power_sensor_);
  LOG_SENSOR("    ", "Charging power", this->charging_power_sensor_);
  LOG_SENSOR("    ", "Discharging power", this->discharging_power_sensor_);
  LOG_SENSOR("    ", "GETPWR cell voltage delta", this->getpwr_cell_voltage_delta_sensor_);
  LOG_SENSOR("    ", "GETPWR minimum cell temperature", this->getpwr_cell_temperature_min_sensor_);
  LOG_SENSOR("    ", "GETPWR maximum cell temperature", this->getpwr_cell_temperature_max_sensor_);
  LOG_SENSOR("    ", "BAT cell current delta", this->bat_cell_current_delta_sensor_);
  LOG_SENSOR("    ", "YamBMS errors bitmask", this->errors_bitmask_sensor_);
  LOG_SENSOR("    ", "Configured cell OVP", this->cell_ovp_sensor_);
  LOG_SENSOR("    ", "Configured cell UVP", this->cell_uvp_sensor_);
  LOG_SENSOR("    ", "Configured balance trigger voltage", this->balance_trigger_voltage_sensor_);
  LOG_BINARY_SENSOR("    ", "Online", this->online_binary_sensor_);
  LOG_BINARY_SENSOR("    ", "Equalizing", this->equalizing_binary_sensor_);
  LOG_BINARY_SENSOR("    ", "Charging allowed", this->charging_allowed_binary_sensor_);
  LOG_BINARY_SENSOR("    ", "Discharging allowed", this->discharging_allowed_binary_sensor_);
}

void PylontechBattery::mark_seen() {
  this->seen_in_presence_cycle_ = true;
}

void PylontechBattery::finish_presence_cycle() {
  this->finish_presence_cycle(true);
}

bool PylontechBattery::finish_presence_cycle(bool completed) {
  const bool was_missing = this->is_missing();
  const bool present = completed && this->seen_in_presence_cycle_;
  this->presence_known_ = true;
  this->present_ = present;
  publish_binary_if_changed(this->online_binary_sensor_, present);
  if (!present && (!was_missing || this->seen_in_presence_cycle_)) {
    this->invalidate_measurements_();
  }
  return present && was_missing;
}

void PylontechBattery::invalidate_measurements_() {
  this->latest_voltage_v_ = this->latest_current_a_ = this->latest_soc_percent_ = NAN;
  this->latest_total_coulomb_ah_ = this->latest_remaining_capacity_ah_ = NAN;
  std::fill_n(this->pwr_indices_, 4, -1);
  std::fill_n(this->getpwr_indices_, 4, -1);
  sensor::Sensor *measurements[] = {
      this->voltage_sensor_, this->current_sensor_, this->power_sensor_, this->charging_power_sensor_,
      this->discharging_power_sensor_, this->soc_sensor_, this->temperature_sensor_, this->mos_temperature_sensor_,
      this->cell_voltage_low_sensor_, this->cell_voltage_high_sensor_, this->temperature_low_sensor_,
      this->cell_voltage_low_index_sensor_, this->cell_voltage_high_index_sensor_,
      this->temperature_low_index_sensor_, this->temperature_high_index_sensor_,
      this->temperature_high_sensor_, this->battery_capacity_sensor_, this->max_charge_current_sensor_,
      this->max_discharge_current_sensor_, this->getpwr_remaining_capacity_sensor_, this->total_coulomb_sensor_,
      this->getpwr_voltage_sensor_, this->getpwr_current_sensor_, this->getpwr_temperature_sensor_,
      this->getpwr_cell_voltage_min_sensor_, this->getpwr_cell_voltage_max_sensor_, this->getpwr_cell_voltage_delta_sensor_,
      this->getpwr_cell_temperature_min_sensor_, this->getpwr_cell_temperature_max_sensor_,
      this->getpwr_cell_voltage_min_index_sensor_, this->getpwr_cell_voltage_max_index_sensor_,
      this->getpwr_cell_temperature_min_index_sensor_, this->getpwr_cell_temperature_max_index_sensor_,
      this->stat_cycle_count_sensor_, this->stat_field_sensors_[39], this->stat_field_sensors_[40],
      this->errors_bitmask_sensor_, this->remaining_energy_sensor_, this->missing_energy_sensor_,
      this->missing_capacity_sensor_, this->charge_time_seconds_sensor_, this->discharge_time_seconds_sensor_,
      this->max_voltage_sensor_, this->charge_times_sensor_, this->charge_sec_sensor_, this->discharge_sec_sensor_,
      this->getpwr_tail_1_sensor_, this->getpwr_tail_2_sensor_,
  };
  for (auto *sensor : measurements) {
    if (sensor != nullptr && sensor->has_state())
      publish_sensor_value(sensor, NAN, true);
  }
  for (auto *sensor : {this->charging_allowed_binary_sensor_, this->discharging_allowed_binary_sensor_}) {
    if (sensor != nullptr && sensor->has_state())
      publish_binary_if_changed(sensor, false);
  }
  if (this->equalizing_binary_sensor_ != nullptr && this->equalizing_binary_sensor_->has_state())
    this->equalizing_binary_sensor_->invalidate_state();
}

void PylontechBattery::publish_extrema_indices_() const {
  sensor::Sensor *sensors[] = {this->cell_voltage_low_index_sensor_, this->cell_voltage_high_index_sensor_,
                              this->temperature_low_index_sensor_, this->temperature_high_index_sensor_};
  for (size_t i = 0; i < 4; ++i) {
    const int index = this->pwr_indices_[i] >= 0 ? this->pwr_indices_[i] : this->getpwr_indices_[i];
    this->publish_sensor_if_changed(sensors[i], index >= 0 ? static_cast<float>(index) : NAN);
  }
}

void PylontechBattery::set_getpwr_extrema_indices(int voltage_min, int voltage_max, int temperature_min,
                                                int temperature_max) {
  this->getpwr_indices_[0] = voltage_min;
  this->getpwr_indices_[1] = voltage_max;
  this->getpwr_indices_[2] = temperature_min;
  this->getpwr_indices_[3] = temperature_max;
  this->publish_extrema_indices_();
}

void PylontechBattery::publish_operating_permissions(const PylontechPowerLine &line) const {
  bool unclassified_alarm_status;
  uint16_t errors = errors_from_power_line(line, unclassified_alarm_status);
  const bool core_states_available =
      alarm_status_available(line.base_state) && alarm_status_available(line.voltage_state) &&
      alarm_status_available(line.current_state) && alarm_status_available(line.temperature_state);
  // A responding module with incomplete or unclassified alarm status must remain
  // in YamBMS SoC aggregation. Keep all recognized bits and raise General Alarm,
  // rather than publishing an unavailable bitmask that excludes the module.
  // Optional fields absent on legacy firmware are not required core states.
  if (!core_states_available || unclassified_alarm_status)
    errors |= 1U << 0;
  bool charging_allowed = true;
  bool discharging_allowed = true;

  if ((errors & ((1U << 0) | (1U << 1) | (1U << 5) | (1U << 6) | (1U << 8) | (1U << 10) |
                 (1U << 11))) != 0) {
    charging_allowed = false;
  }
  if ((errors & ((1U << 0) | (1U << 2) | (1U << 3) | (1U << 4) | (1U << 7) | (1U << 10) |
                 (1U << 11))) != 0) {
    discharging_allowed = false;
  }

  // A generic temperature status does not expose separate charge/discharge limits.
  // Blocking both directions is conservative until the BMS reports Normal again.
  const bool inactive = equals_ignore_case(line.base_state, "sleep") || equals_ignore_case(line.base_state, "off") ||
                        equals_ignore_case(line.base_state, "shutdown");
  if (!core_states_available || unclassified_alarm_status || inactive || !state_is_normal(line.temperature_state) ||
      !state_is_normal(line.battery_temperature_state) || !state_is_normal(line.mos_state)) {
    charging_allowed = false;
    discharging_allowed = false;
  }

  publish_binary_if_changed(this->charging_allowed_binary_sensor_, charging_allowed);
  publish_binary_if_changed(this->discharging_allowed_binary_sensor_, discharging_allowed);
  this->publish_sensor_if_changed(this->errors_bitmask_sensor_, errors);
}

void PylontechBattery::publish_power_line(const PylontechPowerLine &line) {
  this->mark_seen();
  this->latest_voltage_v_ = line.voltage_mv / 1000.0f;
  this->latest_current_a_ = line.current_ma / 1000.0f;
  this->latest_soc_percent_ = line.soc_percent;
  ESP_LOGV(TAG,
           "Publishing battery %d: %.3fV %.3fA %.1fC coulomb=%d%% cell_low=%.3fV cell_high=%.3fV",
           line.battery_address, line.voltage_mv / 1000.0f, line.current_ma / 1000.0f,
           line.temperature_mc / 1000.0f, line.soc_percent, line.voltage_low_mv / 1000.0f,
           line.voltage_high_mv / 1000.0f);

  publish_sensor_if_changed(this->voltage_sensor_, line.voltage_mv / 1000.0f);
  publish_sensor_if_changed(this->current_sensor_, line.current_ma / 1000.0f);
  publish_sensor_if_changed(this->temperature_sensor_, line.temperature_mc / 1000.0f);
  publish_sensor_if_changed(this->temperature_low_sensor_, line.temperature_low_mc / 1000.0f);
  publish_sensor_if_changed(this->temperature_high_sensor_, line.temperature_high_mc / 1000.0f);
  publish_sensor_if_changed(this->cell_voltage_low_sensor_, line.voltage_low_mv / 1000.0f);
  publish_sensor_if_changed(this->cell_voltage_high_sensor_, line.voltage_high_mv / 1000.0f);
  this->pwr_indices_[0] = line.voltage_low_index;
  this->pwr_indices_[1] = line.voltage_high_index;
  this->pwr_indices_[2] = line.temperature_low_index;
  this->pwr_indices_[3] = line.temperature_high_index;
  this->publish_extrema_indices_();
  publish_sensor_if_changed(this->soc_sensor_, line.soc_percent);
  this->publish_power((line.voltage_mv / 1000.0f) * (line.current_ma / 1000.0f));
  publish_sensor_if_changed(this->mos_temperature_sensor_,
                            line.has_mos_temperature ? line.mos_temperature_mc / 1000.0f : NAN);

  publish_text_if_changed(this->base_state_text_sensor_, line.base_state);
  publish_text_if_changed(this->voltage_state_text_sensor_, line.voltage_state);
  publish_text_if_changed(this->current_state_text_sensor_, line.current_state);
  publish_text_if_changed(this->temperature_state_text_sensor_, line.temperature_state);
  publish_text_if_changed(this->battery_voltage_state_text_sensor_, line.battery_voltage_state);
  publish_text_if_changed(this->battery_temperature_state_text_sensor_, line.battery_temperature_state);
  publish_text_if_changed(this->mos_state_text_sensor_, line.mos_state);
  publish_text_if_changed(this->system_alarm_state_text_sensor_, line.system_alarm_state);
  this->publish_operating_permissions(line);
  this->update_time_estimates();
}

void PylontechBattery::publish_voltage(float voltage) const {
  this->latest_voltage_v_ = voltage;
  publish_sensor_if_changed(this->voltage_sensor_, voltage);
  if (!std::isnan(this->latest_current_a_))
    this->publish_power(voltage * this->latest_current_a_);
  this->update_time_estimates();
}

void PylontechBattery::publish_current(float current) const {
  this->latest_current_a_ = current;
  publish_sensor_if_changed(this->current_sensor_, current);
  if (!std::isnan(this->latest_voltage_v_))
    this->publish_power(this->latest_voltage_v_ * current);
  this->update_time_estimates();
}

void PylontechBattery::publish_power(float power) const {
  publish_sensor_if_changed(this->power_sensor_, power);
  publish_sensor_if_changed(this->charging_power_sensor_, std::max(power, 0.0f));
  publish_sensor_if_changed(this->discharging_power_sensor_, std::max(-power, 0.0f));
}

void PylontechBattery::publish_temperature(float temperature) const {
  publish_sensor_if_changed(this->temperature_sensor_, temperature);
}

void PylontechBattery::publish_soc(float soc) const {
  this->latest_soc_percent_ = soc;
  publish_sensor_if_changed(this->soc_sensor_, soc);
  this->update_time_estimates();
}

void PylontechBattery::publish_total_coulomb(float total_coulomb) const {
  this->latest_total_coulomb_ah_ = total_coulomb;
  publish_sensor_if_changed(this->total_coulomb_sensor_, total_coulomb);
  if (!std::isnan(this->latest_voltage_v_))
    publish_sensor_if_changed(this->remaining_energy_sensor_, total_coulomb * this->latest_voltage_v_);
  if (!std::isnan(this->latest_soc_percent_) && this->latest_soc_percent_ > 0.0f) {
    const float missing = std::max(0.0f, total_coulomb * 100.0f / this->latest_soc_percent_ - total_coulomb);
    publish_sensor_if_changed(this->missing_capacity_sensor_, missing);
    if (!std::isnan(this->latest_voltage_v_))
      publish_sensor_if_changed(this->missing_energy_sensor_, missing * this->latest_voltage_v_);
  }
  this->update_time_estimates();
}

void PylontechBattery::publish_max_voltage(float max_voltage) const {
  publish_sensor_if_changed(this->max_voltage_sensor_, max_voltage);
}

void PylontechBattery::publish_charge_times(float charge_times) const {
  publish_sensor_if_changed(this->charge_times_sensor_, charge_times);
}

void PylontechBattery::publish_discharge_sec(float discharge_sec) const {
  publish_sensor_if_changed(this->discharge_sec_sensor_, discharge_sec);
}

void PylontechBattery::publish_charge_sec(float charge_sec) const {
  publish_sensor_if_changed(this->charge_sec_sensor_, charge_sec);
}

void PylontechBattery::publish_device_address(float address) const {
  publish_sensor_if_changed(this->device_address_sensor_, address);
}

void PylontechBattery::publish_cell_number(float cell_number) const {
  publish_sensor_if_changed(this->cell_number_sensor_, cell_number);
}

void PylontechBattery::publish_max_charge_current(float current) const {
  publish_sensor_if_changed(this->max_charge_current_sensor_, current);
}

void PylontechBattery::publish_max_discharge_current(float current) const {
  publish_sensor_if_changed(this->max_discharge_current_sensor_, current);
}

void PylontechBattery::publish_base_state(const std::string &state) const {
  publish_text_if_changed(this->base_state_text_sensor_, state);
}

void PylontechBattery::publish_voltage_state(const std::string &state) const {
  publish_text_if_changed(this->voltage_state_text_sensor_, state);
}

void PylontechBattery::publish_current_state(const std::string &state) const {
  publish_text_if_changed(this->current_state_text_sensor_, state);
}

void PylontechBattery::publish_temperature_state(const std::string &state) const {
  publish_text_if_changed(this->temperature_state_text_sensor_, state);
}

void PylontechBattery::publish_coulomb_state(const std::string &state) const {
  publish_text_if_changed(this->coulomb_state_text_sensor_, state);
}

void PylontechBattery::publish_soh_state(const std::string &state) const {
  publish_text_if_changed(this->soh_state_text_sensor_, state);
}

void PylontechBattery::publish_heater_state(const std::string &state) const {
  publish_text_if_changed(this->heater_state_text_sensor_, state);
}

void PylontechBattery::publish_protect_ena(const std::string &state) const {
  publish_text_if_changed(this->protect_ena_text_sensor_, state);
}

void PylontechBattery::publish_bat_events(const std::string &state) const {
  publish_text_if_changed(this->bat_events_text_sensor_, state);
}

void PylontechBattery::publish_power_events(const std::string &state) const {
  publish_text_if_changed(this->power_events_text_sensor_, state);
}

void PylontechBattery::publish_system_fault(const std::string &state) const {
  publish_text_if_changed(this->system_fault_text_sensor_, state);
}

void PylontechBattery::publish_manufacturer(const std::string &value) const {
  publish_text_if_changed(this->manufacturer_text_sensor_, value);
}

void PylontechBattery::publish_device_name(const std::string &value) const {
  publish_text_if_changed(this->device_name_text_sensor_, value);
}

void PylontechBattery::publish_board(const std::string &value) const {
  publish_text_if_changed(this->board_text_sensor_, value);
}

void PylontechBattery::publish_board_version(const std::string &value) const {
  publish_text_if_changed(this->board_version_text_sensor_, value);
}

void PylontechBattery::publish_main_soft_version(const std::string &value) const {
  publish_text_if_changed(this->main_soft_version_text_sensor_, value);
}

void PylontechBattery::publish_soft_version(const std::string &value) const {
  publish_text_if_changed(this->soft_version_text_sensor_, value);
}

void PylontechBattery::publish_boot_version(const std::string &value) const {
  publish_text_if_changed(this->boot_version_text_sensor_, value);
}

void PylontechBattery::publish_comm_version(const std::string &value) const {
  publish_text_if_changed(this->comm_version_text_sensor_, value);
}

void PylontechBattery::publish_release_date(const std::string &value) const {
  publish_text_if_changed(this->release_date_text_sensor_, value);
}

void PylontechBattery::publish_barcode(const std::string &value) const {
  publish_text_if_changed(this->barcode_text_sensor_, value);
}

void PylontechBattery::publish_specification(const std::string &value) const {
  publish_text_if_changed(this->specification_text_sensor_, value);
}

void PylontechBattery::publish_battery_capacity(float capacity) const {
  publish_sensor_if_changed(this->battery_capacity_sensor_, capacity);
}

void PylontechBattery::publish_epon_port_rate(const std::string &value) const {
  publish_text_if_changed(this->epon_port_rate_text_sensor_, value);
}

void PylontechBattery::publish_console_port_rate(const std::string &value) const {
  publish_text_if_changed(this->console_port_rate_text_sensor_, value);
}

void PylontechBattery::publish_info_response(const std::string &value) const {
  publish_text_if_changed(this->info_response_text_sensor_, value);
}

void PylontechBattery::publish_getpwr_response(const std::string &value) const {
  publish_text_if_changed(this->getpwr_response_text_sensor_, value);
}

void PylontechBattery::publish_stat_response(const std::string &value) const {
  publish_text_if_changed(this->stat_response_text_sensor_, value);
}

void PylontechBattery::publish_bat_response(const std::string &value) const {
  publish_text_if_changed(this->bat_response_text_sensor_, value);
}

void PylontechBattery::publish_soh_response(const std::string &value) const {
  publish_text_if_changed(this->soh_response_text_sensor_, value);
}

void PylontechBattery::publish_stat_cycle_count(float value) const {
  publish_sensor_if_changed(this->stat_cycle_count_sensor_, value);
}

void PylontechBattery::publish_stat_coulomb(float value) const {
  publish_sensor_if_changed(this->stat_coulomb_sensor_, value);
}

void PylontechBattery::publish_stat_field(uint8_t field, float value) const {
  if (field < PYLONTECH_STAT_FIELD_COUNT)
    publish_sensor_if_changed(this->stat_field_sensors_[field], value);
}

void PylontechBattery::publish_getpwr_values(float voltage_mv, float current_ma, float temperature_mc, float residual_ma,
                                              const std::string &base_state, const std::string &voltage_state,
                                              const std::string &current_state,
                                              const std::string &temperature_state) const {
  const float voltage_v = voltage_mv / 1000.0f;
  this->latest_voltage_v_ = voltage_v;
  this->latest_current_a_ = current_ma / 1000.0f;
  const float residual_ah = residual_ma / 1000.0f;
  this->latest_remaining_capacity_ah_ = residual_ah;
  publish_sensor_if_changed(this->getpwr_voltage_sensor_, voltage_v);
  publish_sensor_if_changed(this->getpwr_current_sensor_, current_ma / 1000.0f);
  publish_sensor_if_changed(this->getpwr_temperature_sensor_, temperature_mc / 1000.0f);
  publish_sensor_if_changed(this->getpwr_remaining_capacity_sensor_, residual_ah);
  publish_sensor_if_changed(this->remaining_energy_sensor_, residual_ah * voltage_v);
  if (!std::isnan(this->latest_soc_percent_) && this->latest_soc_percent_ > 0.0f) {
    const float full_capacity_ah = residual_ah * 100.0f / this->latest_soc_percent_;
    const float missing_capacity_ah = std::max(0.0f, full_capacity_ah - residual_ah);
    publish_sensor_if_changed(this->missing_capacity_sensor_, missing_capacity_ah);
    publish_sensor_if_changed(this->missing_energy_sensor_, missing_capacity_ah * voltage_v);
  }

  if (!base_state.empty())
    publish_text_if_changed(this->base_state_text_sensor_, base_state);
  if (!voltage_state.empty())
    publish_text_if_changed(this->voltage_state_text_sensor_, voltage_state);
  if (!current_state.empty())
    publish_text_if_changed(this->current_state_text_sensor_, current_state);
  if (!temperature_state.empty())
    publish_text_if_changed(this->temperature_state_text_sensor_, temperature_state);
  this->update_time_estimates();
}

void PylontechBattery::publish_getpwr_tail(int tail_1_value, int tail_2_value) const {
  publish_sensor_if_changed(this->getpwr_tail_1_sensor_, tail_1_value);
  publish_sensor_if_changed(this->getpwr_tail_2_sensor_, tail_2_value);
}

void PylontechBattery::publish_getpwr_cell_voltage_delta(float value) const {
  publish_sensor_if_changed(this->getpwr_cell_voltage_delta_sensor_, value);
}

void PylontechBattery::publish_getpwr_cell_extrema(float minimum, uint8_t minimum_cell, float maximum,
                                                   uint8_t maximum_cell) const {
  publish_sensor_if_changed(this->getpwr_cell_voltage_min_sensor_, minimum);
  publish_sensor_if_changed(this->getpwr_cell_voltage_min_index_sensor_, minimum_cell);
  publish_sensor_if_changed(this->getpwr_cell_voltage_max_sensor_, maximum);
  publish_sensor_if_changed(this->getpwr_cell_voltage_max_index_sensor_, maximum_cell);
}

void PylontechBattery::publish_getpwr_cell_temperature_extrema(float minimum, uint8_t minimum_cell,
                                                               float maximum, uint8_t maximum_cell) const {
  publish_sensor_if_changed(this->getpwr_cell_temperature_min_sensor_, minimum);
  publish_sensor_if_changed(this->getpwr_cell_temperature_min_index_sensor_, minimum_cell);
  publish_sensor_if_changed(this->getpwr_cell_temperature_max_sensor_, maximum);
  publish_sensor_if_changed(this->getpwr_cell_temperature_max_index_sensor_, maximum_cell);
}

void PylontechBattery::publish_equalizing(bool equalizing) const {
  publish_binary_if_changed(this->equalizing_binary_sensor_, equalizing);
}

void PylontechBattery::update_time_estimates() const {
  if (std::isnan(this->latest_current_a_)) {
    publish_sensor_if_changed(this->charge_time_seconds_sensor_, NAN);
    publish_sensor_if_changed(this->discharge_time_seconds_sensor_, NAN);
    return;
  }

  float remaining_ah = this->latest_remaining_capacity_ah_;
  if (std::isnan(remaining_ah) && !std::isnan(this->latest_total_coulomb_ah_)) {
    remaining_ah = this->latest_total_coulomb_ah_;
  }

  float full_capacity_ah = NAN;
  if (!std::isnan(remaining_ah) && !std::isnan(this->latest_soc_percent_) && this->latest_soc_percent_ > 0.0f) {
    full_capacity_ah = remaining_ah * 100.0f / this->latest_soc_percent_;
  }

  const float min_current_a = 1.0f;
  const float missing_ah = std::isnan(full_capacity_ah) ? NAN : std::max(0.0f, full_capacity_ah - remaining_ah);
  const float charge_seconds = this->latest_current_a_ >= min_current_a
                                   ? (missing_ah / this->latest_current_a_) * 3600.0f
                                   : 0.0f;
  const float discharge_seconds = this->latest_current_a_ <= -min_current_a
                                      ? (remaining_ah / -this->latest_current_a_) * 3600.0f
                                      : 0.0f;
  publish_sensor_if_changed(this->charge_time_seconds_sensor_, charge_seconds);
  publish_sensor_if_changed(this->discharge_time_seconds_sensor_, discharge_seconds);
}

void PylontechBattery::publish_bat_cell_current_delta(float value) const {
  publish_sensor_if_changed(this->bat_cell_current_delta_sensor_, value);
}

void PylontechBattery::publish_cell_voltage(uint8_t cell, int voltage_mv) const {
  if (cell < 1 || cell > PYLONTECH_MAX_CELLS)
    return;
  publish_sensor_if_changed(this->cell_voltage_sensors_[cell - 1], voltage_mv / 1000.0f);
}

void PylontechBattery::publish_cell_detail(uint8_t cell, int voltage_mv, int temperature_mc,
                                           const std::string &voltage_state,
                                           const std::string &temperature_state) const {
  if (cell < 1 || cell > PYLONTECH_MAX_CELLS)
    return;
  this->publish_cell_voltage(cell, voltage_mv);
  auto *temperature_sensor = this->cell_temperature_sensors_[cell - 1];
  publish_sensor_if_changed(temperature_sensor, temperature_mc / 1000.0f);
  auto *voltage_state_sensor = this->cell_voltage_state_text_sensors_[cell - 1];
  uint32_t voltage_state_hash = voltage_state.empty() ? 0 : fnv1a_hash(voltage_state);
  if (voltage_state_sensor != nullptr && voltage_state_hash != 0 &&
      this->last_cell_voltage_state_hashes_[cell - 1] != voltage_state_hash) {
    this->last_cell_voltage_state_hashes_[cell - 1] = voltage_state_hash;
    voltage_state_sensor->publish_state(voltage_state);
  }
  auto *temperature_state_sensor = this->cell_temperature_state_text_sensors_[cell - 1];
  uint32_t temperature_state_hash = temperature_state.empty() ? 0 : fnv1a_hash(temperature_state);
  if (temperature_state_sensor != nullptr && temperature_state_hash != 0 &&
      this->last_cell_temperature_state_hashes_[cell - 1] != temperature_state_hash) {
    this->last_cell_temperature_state_hashes_[cell - 1] = temperature_state_hash;
    temperature_state_sensor->publish_state(temperature_state);
  }
}

void PylontechBattery::publish_bat_cell_detail(uint8_t cell, int voltage_mv, int current_ma, int temperature_mc,
                                               int soc_percent, int coulomb_mah,
                                               const std::string &voltage_state,
                                               const std::string &temperature_state,
                                               const std::string &balance_state) const {
  if (cell < 1 || cell > PYLONTECH_MAX_CELLS)
    return;

  this->publish_cell_detail(cell, voltage_mv, temperature_mc, voltage_state, temperature_state);

  auto *current_sensor = this->bat_cell_current_sensors_[cell - 1];
  publish_sensor_if_changed(current_sensor, current_ma);
  auto *soc_sensor = this->bat_cell_soc_sensors_[cell - 1];
  publish_sensor_if_changed(soc_sensor, soc_percent);
  auto *coulomb_sensor = this->bat_cell_coulomb_sensors_[cell - 1];
  publish_sensor_if_changed(coulomb_sensor, coulomb_mah);
  auto *balance_sensor = this->bat_cell_balance_state_text_sensors_[cell - 1];
  uint32_t balance_state_hash = balance_state.empty() ? 0 : fnv1a_hash(balance_state);
  if (balance_sensor != nullptr && balance_state_hash != 0 &&
      this->last_bat_cell_balance_state_hashes_[cell - 1] != balance_state_hash) {
    this->last_bat_cell_balance_state_hashes_[cell - 1] = balance_state_hash;
    balance_sensor->publish_state(balance_state);
  }
}

void PylontechBattery::publish_soh_cell_detail(uint8_t cell, int voltage_mv, int soh_count,
                                               const std::string &soh_status) const {
  if (cell < 1 || cell > PYLONTECH_MAX_CELLS)
    return;

  auto *voltage_sensor = this->cell_voltage_sensors_[cell - 1];
  publish_sensor_if_changed(voltage_sensor, voltage_mv / 1000.0f);
  auto *count_sensor = this->soh_cell_count_sensors_[cell - 1];
  publish_sensor_if_changed(count_sensor, soh_count);
  auto *status_sensor = this->soh_cell_status_text_sensors_[cell - 1];
  uint32_t soh_status_hash = soh_status.empty() ? 0 : fnv1a_hash(soh_status);
  if (status_sensor != nullptr && soh_status_hash != 0 &&
      this->last_soh_cell_status_hashes_[cell - 1] != soh_status_hash) {
    this->last_soh_cell_status_hashes_[cell - 1] = soh_status_hash;
    status_sensor->publish_state(soh_status);
  }
}

void PylontechComponent::setup() {
  ESP_LOGCONFIG(TAG, "Setting up Pylontech component...");
  this->check_uart_settings(115200, 1, uart::UART_CONFIG_PARITY_NONE, 8);
  this->reserve_aggressive_buffers_();
  this->info_response_buffer_.reserve(160);
  uint16_t flushed = 0;
  while (this->available() != 0) {
    this->read();
    flushed++;
  }
  ESP_LOGV(TAG, "UART buffer flushed: %u bytes discarded", flushed);
  publish_text_if_changed(this->last_error_text_sensor_, "None");
  this->publish_sensor_if_changed(this->consecutive_failures_sensor_, 0);
  this->publish_sensor_if_changed(this->timeout_count_sensor_, 0);
  this->publish_sensor_if_changed(this->uart_queue_high_watermark_sensor_, 0);
  this->publish_sensor_if_changed(this->uart_queue_full_count_sensor_, 0);
  this->publish_sensor_if_changed(this->rx_staging_buffer_used_sensor_, 0);
  this->publish_sensor_if_changed(this->rx_staging_buffer_high_watermark_sensor_, 0);
  this->publish_sensor_if_changed(this->rx_staging_buffer_overflow_count_sensor_, 0);
  this->publish_sensor_if_changed(this->tx_deferred_count_sensor_, 0);
  this->publish_memory_diagnostics_();
  this->publish_configured_role_();
  publish_text_if_changed(this->observed_role_text_sensor_, "Unknown");
  publish_text_if_changed(this->role_validation_text_sensor_, "Not checked");
  this->setup_complete_ = true;
  if (this->enable_us2000b_initialization_) {
    ESP_LOGW(TAG, "US2000B-only initialization enabled; runtime UART baud switching is required");
    this->set_timeout("automatic_us2000b_initialization", 1000,
                      [this]() { this->request_us2000b_initialization(); });
  }
  if (this->enable_info_) {
    ESP_LOGV(TAG, "Automatic info waiting for the first successful fast-loop response");
  } else {
    ESP_LOGV(TAG, "Automatic info disabled");
  }
  if (this->enable_getpwr_) {
    ESP_LOGV(TAG, "GETPWR enabled in fast update loop");
  } else {
    ESP_LOGV(TAG, "GETPWR disabled in fast update loop");
  }
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(10000);
  } else {
    ESP_LOGV(TAG, "Automatic slow loop disabled");
  }
}

void PylontechComponent::dump_config() {
  ESP_LOGCONFIG(TAG, "Pylontech:");
  ESP_LOGCONFIG(TAG, "  Role: %s", this->role_ == PYLONTECH_ROLE_MASTER ? "master" : "slave");
  ESP_LOGCONFIG(TAG, "  Buffer memory mode: %s", this->memory_mode_to_string_());
  ESP_LOGCONFIG(TAG, "  RX staging buffer size: %u bytes", static_cast<unsigned>(this->rx_staging_buffer_size_));
  ESP_LOGCONFIG(TAG, "  Command gap: %ums", static_cast<unsigned>(this->command_gap_ms_));
  ESP_LOGCONFIG(TAG, "  Automatic info: %s", YESNO(this->enable_info_));
  ESP_LOGCONFIG(TAG, "  Info interval: %ums", static_cast<unsigned>(this->info_interval_));
  ESP_LOGCONFIG(TAG, "  Info startup delay: %ums", static_cast<unsigned>(this->info_startup_delay_));
  ESP_LOGCONFIG(TAG, "  GETPWR in fast loop: %s", YESNO(this->enable_getpwr_));
  ESP_LOGCONFIG(TAG, "  Automatic stat: %s", YESNO(this->enable_stat_));
  ESP_LOGCONFIG(TAG, "  Automatic bat: %s", YESNO(this->enable_bat_));
  ESP_LOGCONFIG(TAG, "  Automatic soh: %s", YESNO(this->enable_soh_));
  ESP_LOGCONFIG(TAG, "  Publish only changes: %s", YESNO(this->publish_only_changes_));
  ESP_LOGCONFIG(TAG, "  Login debug recovery: %s", YESNO(this->enable_login_debug_recovery_));
  ESP_LOGCONFIG(TAG, "  US2000B initialization: %s", YESNO(this->enable_us2000b_initialization_));
  ESP_LOGCONFIG(TAG, "  Slow interval: %ums", static_cast<unsigned>(this->slow_interval_));
  uint8_t slow_command_count = static_cast<uint8_t>(this->enable_stat_) + static_cast<uint8_t>(this->enable_bat_) +
                               static_cast<uint8_t>(this->enable_soh_);
  if (this->slow_interval_ < 30000 && slow_command_count > 1) {
    ESP_LOGW(TAG, "Slow interval below 30s with %u slow commands enabled may delay the fast loop",
             slow_command_count);
  }
  ESP_LOGCONFIG(TAG, "  Battery listener count: %u", static_cast<unsigned>(this->batteries_.size()));
  LOG_SENSOR("  ", "System voltage", this->system_voltage_sensor_);
  LOG_SENSOR("  ", "System current", this->system_current_sensor_);
  LOG_SENSOR("  ", "System SOC", this->system_soc_sensor_);
  LOG_SENSOR("  ", "System SOH", this->system_soh_sensor_);
  LOG_TEXT_SENSOR("  ", "System status", this->system_status_text_sensor_);
  LOG_BINARY_SENSOR("  ", "Protocol online", this->protocol_online_binary_sensor_);
  LOG_TEXT_SENSOR("  ", "Last command", this->last_command_text_sensor_);
  LOG_TEXT_SENSOR("  ", "Last error", this->last_error_text_sensor_);
  LOG_TEXT_SENSOR("  ", "Configured role", this->configured_role_text_sensor_);
  LOG_TEXT_SENSOR("  ", "Observed role", this->observed_role_text_sensor_);
  LOG_TEXT_SENSOR("  ", "Role validation", this->role_validation_text_sensor_);
  LOG_SENSOR("  ", "Response time", this->response_time_sensor_);
  LOG_SENSOR("  ", "Consecutive failures", this->consecutive_failures_sensor_);
  LOG_SENSOR("  ", "Timeout count", this->timeout_count_sensor_);
  LOG_SENSOR("  ", "UART queue high watermark", this->uart_queue_high_watermark_sensor_);
  LOG_SENSOR("  ", "UART queue pause count", this->uart_queue_full_count_sensor_);
  LOG_SENSOR("  ", "RX staging buffer used", this->rx_staging_buffer_used_sensor_);
  LOG_SENSOR("  ", "RX staging high watermark", this->rx_staging_buffer_high_watermark_sensor_);
  LOG_SENSOR("  ", "RX staging overflow count", this->rx_staging_buffer_overflow_count_sensor_);
  LOG_SENSOR("  ", "Buffer internal capacity", this->buffer_internal_capacity_sensor_);
  LOG_SENSOR("  ", "Buffer PSRAM capacity", this->buffer_psram_capacity_sensor_);
  LOG_SENSOR("  ", "Buffer total capacity", this->buffer_total_capacity_sensor_);
  LOG_SENSOR("  ", "TX deferred count", this->tx_deferred_count_sensor_);
  LOG_TEXT_SENSOR("  ", "Memory mode", this->memory_mode_text_sensor_);
  for (auto *battery : this->batteries_) {
    if (battery != nullptr) {
      battery->dump_config();
    }
  }
  LOG_UPDATE_INTERVAL(this);
}

void PylontechComponent::abort_active_sequences_() {
  const char *timeouts[] = {"automatic_info",          "automatic_slow",       "clear_info_context",
                            "clear_getpwr_context",    "clear_stat_context",   "clear_bat_context",
                            "clear_soh_context",       "send_next_info",       "send_next_getpwr",
                            "send_next_stat",          "send_next_bat",        "send_next_soh",
                            "response_capture_timeout", "send_pwr_after_pwrsys_complete",
                            "send_getpwr_after_pwr_complete", "login_debug_complete",
                            "automatic_us2000b_initialization", "us2000b_send_frame", "us2000b_restore_baud",
                            "us2000b_complete", "login_debug_retry_fast", "us2000b_retry_fast",
                            "command_prompt_fallback", "command_timeout_cooldown", "command_gap_send",
                            "send_pwr_after_pwrsys_timeout", "login_debug_after_pwrsys_reject"};
  for (const char *timeout : timeouts) {
    this->cancel_timeout(timeout);
  }

  this->info_busy_until_ms_ = 0;
  this->getpwr_busy_until_ms_ = 0;
  this->stat_busy_until_ms_ = 0;
  this->bat_busy_until_ms_ = 0;
  this->soh_busy_until_ms_ = 0;
  this->active_info_address_ = 0;
  this->active_getpwr_address_ = 0;
  this->active_stat_address_ = 0;
  this->active_bat_address_ = 0;
  this->active_soh_address_ = 0;
  this->next_info_address_ = 0;
  this->next_getpwr_address_ = 0;
  this->next_stat_address_ = 0;
  this->next_bat_address_ = 0;
  this->next_soh_address_ = 0;
  this->pending_info_request_ = false;
  this->pending_stat_request_ = false;
  this->pending_bat_request_ = false;
  this->pending_soh_request_ = false;
  this->pending_slow_request_ = false;
  this->pending_bat_after_stat_ = false;
  this->pending_soh_after_stat_ = false;
  this->pending_soh_after_bat_ = false;
  this->pending_pwr_after_pwrsys_ = false;
  this->pending_getpwr_after_pwr_ = false;
  this->pending_pwrsys_retry_after_login_debug_ = false;
  this->active_slow_sequence_ = false;
  this->response_capture_command_.clear();
  this->login_debug_active_ = false;
#if defined(USE_ESP32) || defined(USE_ESP8266)
  if (this->us2000b_initialization_active_) {
    this->parent_->set_baud_rate(this->us2000b_original_baud_rate_);
    this->parent_->load_settings(false);
  }
#endif
  this->us2000b_initialization_active_ = false;
  this->pending_login_debug_ = false;
  this->pending_us2000b_initialization_ = false;
  this->waiting_for_prompt_ = false;
  this->pending_prompt_callback_ = nullptr;
  this->expected_command_echo_.clear();
  this->received_command_echo_.clear();
  this->pending_tx_command_.clear();
  this->pending_tx_command_active_ = false;
  this->command_gap_until_ms_ = 0;
  this->command_cooldown_until_ms_ = 0;
  this->diagnostic_active_command_ = nullptr;
  this->diagnostic_active_address_ = 0;
  this->fast_command_failures_ = 0;
  if (this->protocol_online_binary_sensor_ != nullptr && this->protocol_online_binary_sensor_->has_state())
    publish_binary_if_changed(this->protocol_online_binary_sensor_, false);
  this->info_response_buffer_.clear();
  this->info_full_response_buffer_.clear();
  this->getpwr_response_buffer_.clear();
  this->stat_response_buffer_.clear();
  this->bat_response_buffer_.clear();
  this->soh_response_buffer_.clear();
  for (auto &buffer : this->buffer_) {
    buffer.clear();
  }
  this->buffer_index_read_ = 0;
  this->buffer_index_write_ = 0;
  this->rx_staging_read_ = 0;
  this->rx_staging_write_ = 0;
  this->rx_staging_count_ = 0;
  this->publish_rx_staging_used_();
  while (this->available() > 0) {
    this->read();
  }
  this->first_fast_response_received_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(10000);
  }
}

void PylontechComponent::on_fast_command_success_() {
  if (this->first_fast_response_received_) {
    return;
  }
  this->first_fast_response_received_ = true;
  if (this->enable_info_) {
    this->schedule_next_automatic_info_(this->info_startup_delay_);
  }
}

void PylontechComponent::set_force_slave_mode(bool force_slave) {
  this->abort_active_sequences_();
  this->role_ = force_slave ? PYLONTECH_ROLE_SLAVE : PYLONTECH_ROLE_MASTER;
  this->has_observed_role_ = false;
  this->publish_configured_role_();
  publish_text_if_changed(this->observed_role_text_sensor_, "Unknown");
  publish_text_if_changed(this->role_validation_text_sensor_, "Not checked");
  ESP_LOGI(TAG, "Runtime role changed to %s", this->is_slave_mode() ? "slave" : "master");
}

void PylontechComponent::publish_configured_role_() {
  publish_text_if_changed(this->configured_role_text_sensor_,
                          this->role_ == PYLONTECH_ROLE_MASTER ? "Master" : "Slave");
}

void PylontechComponent::observe_role_(PylontechRole role) {
  const bool changed = !this->has_observed_role_ || this->observed_role_ != role;
  this->has_observed_role_ = true;
  this->observed_role_ = role;
  publish_text_if_changed(this->observed_role_text_sensor_, role == PYLONTECH_ROLE_MASTER ? "Master" : "Slave");
  publish_text_if_changed(this->role_validation_text_sensor_, role == this->role_ ? "OK" : "Mismatch");
  if (changed && role != this->role_) {
    ESP_LOGW(TAG, "Configured role is %s, but the PWR response looks like %s mode",
             this->role_ == PYLONTECH_ROLE_MASTER ? "master" : "slave",
             role == PYLONTECH_ROLE_MASTER ? "master" : "slave");
  }
}

bool PylontechComponent::looks_like_slave_power_line_(const std::string &line) const {
  std::string key;
  std::string value;
  if (!this->extract_key_value_(line, &key, &value)) {
    return false;
  }
  return key == "Voltage" || key == "Current" || key == "Temperature" || key == "Coulomb" ||
         key == "Total Coulomb" || key == "Max Voltage" || key == "Charge Times" ||
         key == "Discharge Sec." || key == "Charge Sec." || key == "Basic Status" ||
         key == "Volt Status" || key == "Current Status" || key == "Tmpr. Status" ||
         key == "Coul. Status" || key == "Soh. Status" || key == "Heater Status" ||
         key == "Protect ENA" || key == "Bat Events" || key == "Power Events" || key == "System Fault";
}

void PylontechComponent::set_enable_info(bool enable) {
  this->enable_info_ = enable;
  ESP_LOGV(TAG, "Automatic info option set to %s", YESNO(enable));
  if (!this->setup_complete_) {
    return;
  }
  if (enable && this->first_fast_response_received_) {
    this->schedule_next_automatic_info_(this->info_startup_delay_);
  } else {
    this->cancel_timeout("automatic_info");
  }
}

void PylontechComponent::set_info_startup_delay(uint32_t delay) {
  this->info_startup_delay_ = delay;
  ESP_LOGV(TAG, "Automatic info startup delay set to %ums", delay);
  if (this->setup_complete_ && this->enable_info_ && this->first_fast_response_received_) {
    this->schedule_next_automatic_info_(delay);
  }
}

void PylontechComponent::set_enable_getpwr(bool enable) {
  this->enable_getpwr_ = enable;
  ESP_LOGV(TAG, "GETPWR fast-loop option set to %s", YESNO(enable));
}

void PylontechComponent::set_enable_stat(bool enable) {
  this->enable_stat_ = enable;
  ESP_LOGV(TAG, "Automatic stat option set to %s", YESNO(enable));
  if (!this->setup_complete_) {
    return;
  }
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(10000);
  } else {
    this->cancel_timeout("automatic_slow");
  }
}

void PylontechComponent::set_enable_bat(bool enable) {
  this->enable_bat_ = enable;
  ESP_LOGV(TAG, "Automatic bat option set to %s", YESNO(enable));
  if (!this->setup_complete_) {
    return;
  }
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(10000);
  } else {
    this->cancel_timeout("automatic_slow");
  }
}

void PylontechComponent::set_enable_soh(bool enable) {
  this->enable_soh_ = enable;
  ESP_LOGV(TAG, "Automatic soh option set to %s", YESNO(enable));
  if (!this->setup_complete_) {
    return;
  }
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(10000);
  } else {
    this->cancel_timeout("automatic_slow");
  }
}

void PylontechComponent::set_rx_staging_buffer_size(uint32_t size) {
  if (size < 512) {
    size = 512;
  }
  this->rx_staging_buffer_size_ = size;
  this->rx_staging_buffer_.clear();
  this->rx_staging_buffer_.resize(size);
  this->rx_staging_read_ = 0;
  this->rx_staging_write_ = 0;
  this->rx_staging_count_ = 0;
  this->diagnostic_rx_staging_buffer_high_watermark_ = 0;
  this->diagnostic_rx_staging_buffer_overflow_count_ = 0;
}

void PylontechComponent::set_publish_only_changes(bool enable) {
  this->publish_only_changes_ = enable;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr) {
      battery->set_publish_only_changes(enable);
    }
  }
}

void PylontechComponent::register_battery(PylontechBattery *battery) {
  if (battery == nullptr) {
    return;
  }
  battery->set_publish_only_changes(this->publish_only_changes_);
  this->batteries_.push_back(battery);
}

void PylontechComponent::update() {
  const uint32_t now = millis();
  if (this->command_busy_()) {
    ESP_LOGV(TAG, "Skipping regular update while another Pylontech sequence is active");
    return;
  }

  if (this->is_slave_mode()) {
    ESP_LOGV(TAG, "TX: pwr (slave mode)");
    this->pending_pwr_after_pwrsys_ = false;
    this->pending_getpwr_after_pwr_ = this->enable_getpwr_;
    this->start_response_capture_("pwr");
    this->write_console_command_("pwr");
  } else {
    ESP_LOGV(TAG, "TX: pwrsys");
    this->pending_pwr_after_pwrsys_ = true;
    this->pending_getpwr_after_pwr_ = this->enable_getpwr_;
    this->start_response_capture_("pwrsys");
    this->write_console_command_("pwrsys");
  }
}

void PylontechComponent::schedule_next_automatic_info_(uint32_t delay) {
  if (!this->enable_info_) {
    ESP_LOGV(TAG, "Automatic info not scheduled because it is disabled");
    return;
  }
  this->cancel_timeout("automatic_info");
  ESP_LOGV(TAG, "Automatic info scheduled in %ums", delay);
  this->set_timeout("automatic_info", delay, [this]() {
    if (this->command_busy_()) {
      ESP_LOGV(TAG, "Automatic info queued because another Pylontech sequence is active");
      this->pending_info_request_ = true;
      return;
    }
    ESP_LOGV(TAG, "Starting automatic info sequence");
    if (!this->start_info_sequence_()) {
      ESP_LOGW(TAG, "Automatic info sequence could not start; retrying in 10s");
      this->schedule_next_automatic_info_(10000);
      return;
    }
    this->schedule_next_automatic_info_(this->info_interval_);
  });
}

bool PylontechComponent::request_info_update() {
  if (this->command_busy_()) {
    ESP_LOGV(TAG, "Info request queued because another Pylontech sequence is already active");
    this->pending_info_request_ = true;
    return false;
  }
  if (this->enable_info_) {
    this->schedule_next_automatic_info_(this->info_interval_);
  }
  return this->start_info_sequence_();
}

bool PylontechComponent::request_getpwr_update() {
  if (this->command_busy_()) {
    ESP_LOGV(TAG, "Getpwr request ignored because another Pylontech sequence is already active");
    return false;
  }
  return this->start_getpwr_sequence_();
}

void PylontechComponent::schedule_next_automatic_slow_(uint32_t delay) {
  if (!this->enable_stat_ && !this->enable_bat_ && !this->enable_soh_) {
    ESP_LOGV(TAG, "Automatic slow loop not scheduled because it is disabled");
    return;
  }
  this->cancel_timeout("automatic_slow");
  ESP_LOGV(TAG, "Automatic slow loop scheduled in %ums", delay);
  this->set_timeout("automatic_slow", delay, [this]() {
    if (this->command_busy_()) {
      ESP_LOGV(TAG, "Automatic slow loop queued because another Pylontech sequence is active");
      this->pending_slow_request_ = true;
      return;
    }
    ESP_LOGV(TAG, "Starting automatic slow loop sequence");
    if (!this->start_slow_sequence_()) {
      ESP_LOGW(TAG, "Automatic slow loop could not start; retrying in 10s");
      this->schedule_next_automatic_slow_(10000);
      return;
    }
  });
}

bool PylontechComponent::request_stat_update() {
  if (this->command_busy_()) {
    if (!this->pending_stat_request_) {
      ESP_LOGV(TAG, "Stat request queued because another Pylontech sequence is already active");
    } else {
      ESP_LOGV(TAG, "Stat request already queued");
    }
    this->pending_stat_request_ = true;
    return false;
  }
  this->pending_stat_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  return this->start_stat_sequence_();
}

bool PylontechComponent::request_bat_update() {
  if (this->command_busy_()) {
    if (!this->pending_bat_request_) {
      ESP_LOGV(TAG, "Bat request queued because another Pylontech sequence is already active");
    } else {
      ESP_LOGV(TAG, "Bat request already queued");
    }
    this->pending_bat_request_ = true;
    return false;
  }
  this->pending_bat_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  return this->start_bat_sequence_();
}

bool PylontechComponent::request_soh_update() {
  if (this->command_busy_()) {
    if (!this->pending_soh_request_) {
      ESP_LOGV(TAG, "Soh request queued because another Pylontech sequence is already active");
    } else {
      ESP_LOGV(TAG, "Soh request already queued");
    }
    this->pending_soh_request_ = true;
    return false;
  }
  this->pending_soh_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  return this->start_soh_sequence_();
}

bool PylontechComponent::request_login_debug() {
  if (this->command_busy_()) {
    this->pending_login_debug_ = true;
    return false;
  }
  return this->start_login_debug_();
}

bool PylontechComponent::request_us2000b_initialization() {
  if (this->command_busy_()) {
    this->pending_us2000b_initialization_ = true;
    return false;
  }
  return this->start_us2000b_initialization_();
}

bool PylontechComponent::start_login_debug_() {
  if (this->login_debug_active_ || this->us2000b_initialization_active_) {
    return false;
  }
  this->login_debug_active_ = true;
  this->pending_login_debug_ = false;
  this->last_login_debug_recovery_ms_ = millis();
  this->login_debug_recovery_has_run_ = true;
  publish_text_if_changed(this->last_command_text_sensor_, "LOGIN DEBUG");
  ESP_LOGI(TAG, "TX: login debug");
  this->write_console_command_("login debug");
  this->set_timeout("login_debug_complete", 500, [this]() {
    this->login_debug_active_ = false;
    this->set_timeout("login_debug_retry_fast", 250, [this]() {
      if (this->pending_pwrsys_retry_after_login_debug_ && !this->command_busy_()) {
        this->pending_pwrsys_retry_after_login_debug_ = false;
        ESP_LOGI(TAG, "Retrying PWRSYS after login debug recovery");
        this->pending_pwr_after_pwrsys_ = true;
        this->pending_getpwr_after_pwr_ = this->enable_getpwr_;
        this->start_response_capture_("pwrsys");
        this->write_console_command_("pwrsys");
      } else if (!this->command_busy_()) {
        this->update();
      }
    });
    this->process_pending_requests_();
  });
  return true;
}

bool PylontechComponent::start_us2000b_initialization_() {
#if defined(USE_ESP32) || defined(USE_ESP8266)
  if (this->us2000b_initialization_active_ || this->login_debug_active_) {
    return false;
  }
  static const uint8_t US2000B_INIT_FRAME[] = {0x7E, 0x32, 0x30, 0x30, 0x31, 0x34, 0x36, 0x38,
                                               0x32, 0x43, 0x30, 0x30, 0x34, 0x38, 0x35, 0x32,
                                               0x30, 0x46, 0x43, 0x43, 0x33, 0x0D};
  this->us2000b_initialization_active_ = true;
  this->pending_us2000b_initialization_ = false;
  this->last_login_debug_recovery_ms_ = millis();
  this->login_debug_recovery_has_run_ = true;
  this->us2000b_original_baud_rate_ = this->parent_->get_baud_rate();
  if (this->us2000b_original_baud_rate_ != 115200) {
    ESP_LOGW(TAG, "US2000B initialization expects normal operation at 115200 baud, configured baud is %u",
             static_cast<unsigned>(this->us2000b_original_baud_rate_));
  }
  publish_text_if_changed(this->last_command_text_sensor_, "US2000B INIT");
  ESP_LOGW(TAG, "Starting US2000B-only initialization at 1200 baud");
  this->parent_->set_baud_rate(1200);
  this->parent_->load_settings(false);
  this->set_timeout("us2000b_send_frame", 100, [this]() {
    this->write_array(US2000B_INIT_FRAME, sizeof(US2000B_INIT_FRAME));
  });
  this->set_timeout("us2000b_restore_baud", 600, [this]() {
    this->parent_->set_baud_rate(115200);
    this->parent_->load_settings(false);
    this->write_console_command_("login debug");
  });
  this->set_timeout("us2000b_complete", 1200, [this]() { this->finish_us2000b_initialization_(); });
  return true;
#else
  ESP_LOGE(TAG, "US2000B initialization requires a platform supporting runtime UART reload");
  return false;
#endif
}

void PylontechComponent::finish_us2000b_initialization_() {
  this->us2000b_initialization_active_ = false;
  this->fast_command_failures_ = 0;
  ESP_LOGI(TAG, "US2000B initialization sequence complete");
  this->set_timeout("us2000b_retry_fast", 250, [this]() {
    if (!this->command_busy_()) {
      this->update();
    }
  });
  this->process_pending_requests_();
}

bool PylontechComponent::start_info_sequence_() {
  const uint32_t now = millis();
  ESP_LOGV(TAG, "Preparing info sequence for %u declared battery listener(s)",
           static_cast<unsigned>(this->batteries_.size()));
  if (this->is_slave_mode()) {
    if (this->battery_is_missing_(1))
      return false;
    this->next_info_address_ = 0;
    this->send_info_for_address_(1);
    this->info_busy_until_ms_ = now + 3000;
    this->set_timeout("clear_info_context", 3000, [this]() { this->clear_info_context_(); });
    return true;
  }

  uint8_t first_address = this->next_battery_address_(0);
  if (first_address == 0) {
    return false;
  }
  this->next_info_address_ = this->next_battery_address_(first_address);
  this->send_info_for_address_(first_address);
  uint32_t timeout = (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000;
  this->info_busy_until_ms_ = now + timeout;
  this->set_timeout("clear_info_context", timeout, [this]() { this->clear_info_context_(); });
  return true;
}

void PylontechComponent::send_info_for_address_(uint8_t address) {
  this->active_info_address_ = address;
  this->begin_diagnostic_command_("INFO", address);
  this->info_response_buffer_.clear();
  this->info_full_response_buffer_.clear();
  this->info_response_truncated_ = false;
  if (this->wants_info_response_(address)) {
    this->info_full_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  }

  if (this->is_slave_mode() || address <= 1) {
    ESP_LOGV(TAG, "TX: info (battery %u, line parser v4)", address);
    this->write_console_command_("info");
    return;
  }

  char command[16];
  std::snprintf(command, sizeof(command), "info %u", address);
  ESP_LOGV(TAG, "TX: info %u (line parser v4)", address);
  this->write_console_command_(command);
}

bool PylontechComponent::start_getpwr_sequence_() {
  const uint32_t now = millis();
  this->system_getpwr_extrema_valid_ = false;
  this->system_getpwr_temperature_valid_ = false;
  ESP_LOGV(TAG, "Preparing getpwr sequence for %u declared battery listener(s)",
           static_cast<unsigned>(this->batteries_.size()));

  if (this->is_slave_mode()) {
    if (this->battery_is_missing_(1))
      return false;
    this->next_getpwr_address_ = 0;
    this->send_getpwr_for_address_(1);
    this->getpwr_busy_until_ms_ = now + 1500;
    this->set_timeout("clear_getpwr_context", 1500, [this]() { this->clear_getpwr_context_(); });
    return true;
  }

  uint8_t first_address = this->next_battery_address_(0);
  if (first_address == 0) {
    return false;
  }
  this->next_getpwr_address_ = this->next_battery_address_(first_address);
  this->send_getpwr_for_address_(first_address);
  this->getpwr_busy_until_ms_ = now + (static_cast<uint32_t>(this->batteries_.size()) * 2500) + 2000;
  this->set_timeout("clear_getpwr_context", (static_cast<uint32_t>(this->batteries_.size()) * 2500) + 2000,
                    [this]() { this->clear_getpwr_context_(); });
  return true;
}

void PylontechComponent::send_getpwr_for_address_(uint8_t address) {
  this->active_getpwr_address_ = address;
  this->begin_diagnostic_command_("GETPWR", address);
  this->active_getpwr_cell_ = 0;
  this->active_getpwr_tail_published_ = false;
  this->active_getpwr_tail_pending_ = false;
  this->active_getpwr_tail_1_value_ = 0;
  this->active_getpwr_summary_field_count_ = 0;
  this->active_getpwr_cell_field_ = 0;
  this->active_getpwr_cell_voltage_mv_ = 0;
  this->active_getpwr_cell_temperature_mc_ = 0;
  this->active_getpwr_cell_voltage_min_mv_ = 0;
  this->active_getpwr_cell_voltage_max_mv_ = 0;
  this->active_getpwr_cell_voltage_count_ = 0;
  this->active_getpwr_cell_voltage_min_index_ = 0;
  this->active_getpwr_cell_voltage_max_index_ = 0;
  this->active_getpwr_cell_temperature_min_mc_ = 0;
  this->active_getpwr_cell_temperature_max_mc_ = 0;
  this->active_getpwr_cell_temperature_count_ = 0;
  this->active_getpwr_cell_temperature_min_index_ = 0;
  this->active_getpwr_cell_temperature_max_index_ = 0;
  this->active_getpwr_cell_voltage_state_.clear();
  this->active_getpwr_cell_temperature_state_.clear();
  this->getpwr_response_buffer_.clear();
  this->getpwr_response_truncated_ = false;
  if (this->wants_getpwr_response_(address)) {
    this->getpwr_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  }

  if (address <= 1) {
    ESP_LOGV(TAG, "TX: getpwr (battery %u)", address);
    this->write_console_command_("getpwr");
    return;
  }

  char command[16];
  std::snprintf(command, sizeof(command), "getpwr %u", address);
  ESP_LOGV(TAG, "TX: getpwr %u", address);
  this->write_console_command_(command);
}

bool PylontechComponent::start_stat_sequence_() {
  const uint32_t now = millis();
  ESP_LOGV(TAG, "Preparing stat sequence for %u declared battery listener(s)",
           static_cast<unsigned>(this->batteries_.size()));

  if (this->is_slave_mode()) {
    if (this->battery_is_missing_(1))
      return false;
    this->next_stat_address_ = 0;
    this->send_stat_for_address_(1);
    this->stat_busy_until_ms_ = now + 1500;
    this->set_timeout("clear_stat_context", 1500, [this]() { this->clear_stat_context_(); });
    return true;
  }

  uint8_t first_address = this->next_battery_address_(0);
  if (first_address == 0) {
    return false;
  }
  this->next_stat_address_ = this->next_battery_address_(first_address);
  this->send_stat_for_address_(first_address);
  this->stat_busy_until_ms_ = now + (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000;
  this->set_timeout("clear_stat_context", (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000,
                    [this]() { this->clear_stat_context_(); });
  return true;
}

void PylontechComponent::send_stat_for_address_(uint8_t address) {
  this->active_stat_address_ = address;
  this->begin_diagnostic_command_("STAT", address);
  this->stat_response_buffer_.clear();
  this->stat_response_truncated_ = false;
  if (this->wants_stat_response_(address)) {
    this->stat_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  }

  if (this->is_slave_mode() || address <= 1) {
    ESP_LOGV(TAG, "TX: stat (battery %u)", address);
    this->write_console_command_("stat");
    return;
  }

  char command[16];
  std::snprintf(command, sizeof(command), "stat %u", address);
  ESP_LOGV(TAG, "TX: stat %u", address);
  this->write_console_command_(command);
}

bool PylontechComponent::start_slow_sequence_() {
  this->pending_bat_after_stat_ = false;
  this->pending_soh_after_stat_ = false;
  this->pending_soh_after_bat_ = false;
  this->active_slow_sequence_ = true;
  if (this->enable_stat_) {
    this->pending_bat_after_stat_ = this->enable_bat_;
    this->pending_soh_after_stat_ = !this->enable_bat_ && this->enable_soh_;
    this->pending_soh_after_bat_ = this->enable_bat_ && this->enable_soh_;
    if (this->start_stat_sequence_()) {
      return true;
    }
    this->active_slow_sequence_ = false;
    return false;
  }
  if (this->enable_bat_) {
    this->pending_soh_after_bat_ = this->enable_soh_;
    if (this->start_bat_sequence_()) {
      return true;
    }
    this->active_slow_sequence_ = false;
    return false;
  }
  if (this->enable_soh_) {
    if (this->start_soh_sequence_()) {
      return true;
    }
    this->active_slow_sequence_ = false;
    return false;
  }
  this->active_slow_sequence_ = false;
  return false;
}

bool PylontechComponent::start_bat_sequence_() {
  const uint32_t now = millis();
  ESP_LOGV(TAG, "Preparing bat sequence for %u declared battery listener(s)",
           static_cast<unsigned>(this->batteries_.size()));

  if (this->is_slave_mode()) {
    if (this->battery_is_missing_(1))
      return false;
    this->next_bat_address_ = 0;
    this->send_bat_for_address_(1);
    this->bat_busy_until_ms_ = now + 2000;
    this->set_timeout("clear_bat_context", 2000, [this]() { this->clear_bat_context_(); });
    return true;
  }

  uint8_t first_address = this->next_battery_address_(0);
  if (first_address == 0) {
    return false;
  }
  this->next_bat_address_ = this->next_battery_address_(first_address);
  this->send_bat_for_address_(first_address);
  this->bat_busy_until_ms_ = now + (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000;
  this->set_timeout("clear_bat_context", (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000,
                    [this]() { this->clear_bat_context_(); });
  return true;
}

void PylontechComponent::send_bat_for_address_(uint8_t address) {
  this->active_bat_address_ = address;
  this->begin_diagnostic_command_("BAT", address);
  this->active_bat_cell_current_min_ma_ = 0;
  this->active_bat_cell_current_max_ma_ = 0;
  this->active_bat_cell_current_count_ = 0;
  this->active_bat_equalizing_ = false;
  this->active_bat_balance_state_seen_ = false;
  this->bat_response_buffer_.clear();
  this->bat_response_truncated_ = false;
  if (this->wants_bat_response_(address)) {
    this->bat_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  }

  if (this->is_slave_mode() || address <= 1) {
    ESP_LOGV(TAG, "TX: bat (battery %u)", address);
    this->write_console_command_("bat");
    return;
  }

  char command[16];
  std::snprintf(command, sizeof(command), "bat %u", address);
  ESP_LOGV(TAG, "TX: bat %u", address);
  this->write_console_command_(command);
}

bool PylontechComponent::start_soh_sequence_() {
  const uint32_t now = millis();
  if (this->is_slave_mode()) {
    if (this->battery_is_missing_(1))
      return false;
    this->next_soh_address_ = 0;
    this->send_soh_for_address_(1);
    this->soh_busy_until_ms_ = now + 3000;
    this->set_timeout("clear_soh_context", 3000, [this]() { this->clear_soh_context_(); });
    return true;
  }

  uint8_t first_address = this->next_battery_address_(0);
  if (first_address == 0) {
    return false;
  }
  this->next_soh_address_ = this->next_battery_address_(first_address);
  this->send_soh_for_address_(first_address);
  this->soh_busy_until_ms_ = now + (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000;
  this->set_timeout("clear_soh_context", (static_cast<uint32_t>(this->batteries_.size()) * 3000) + 2000,
                    [this]() { this->clear_soh_context_(); });
  return true;
}

void PylontechComponent::send_soh_for_address_(uint8_t address) {
  this->active_soh_address_ = address;
  this->begin_diagnostic_command_("SOH", address);
  this->soh_response_buffer_.clear();
  this->soh_response_truncated_ = false;
  if (this->wants_soh_response_(address)) {
    this->soh_response_buffer_.reserve(PYLONTECH_MAX_INFO_RESPONSE_LENGTH);
  }

  if (this->is_slave_mode() || address <= 1) {
    ESP_LOGV(TAG, "TX: soh (battery %u)", address);
    this->write_console_command_("soh");
    return;
  }

  char command[16];
  std::snprintf(command, sizeof(command), "soh %u", address);
  ESP_LOGV(TAG, "TX: soh %u", address);
  this->write_console_command_(command);
}

bool PylontechComponent::has_battery_address_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address) {
      return true;
    }
  }
  return false;
}

uint8_t PylontechComponent::next_battery_address_(uint8_t after) const {
  uint8_t next = 0;
  for (auto *battery : this->batteries_) {
    if (battery == nullptr || battery->address() <= after || battery->is_missing()) {
      continue;
    }
    if (next == 0 || battery->address() < next) {
      next = battery->address();
    }
  }
  return next;
}

bool PylontechComponent::battery_is_missing_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address)
      return battery->is_missing();
  }
  return false;
}

void PylontechComponent::clear_info_context_() {
  const bool timed_out = this->active_info_address_ != 0;
  ESP_LOGV(TAG, "Info sequence complete");
  this->cancel_timeout("send_next_info");
  this->timeout_diagnostic_command_();
  if (timed_out)
    this->start_timeout_cooldown_();
  this->info_busy_until_ms_ = 0;
  this->active_info_address_ = 0;
  this->next_info_address_ = 0;
  this->info_response_buffer_.clear();
  this->info_full_response_buffer_.clear();
  this->info_response_truncated_ = false;
  this->process_pending_requests_();
}

void PylontechComponent::loop() {
  uint8_t data;
  uint16_t bytes_read = 0;

  while (this->available() > 0 && bytes_read < PYLONTECH_MAX_BYTES_PER_LOOP) {
    if (this->read_byte(&data)) {
      bytes_read++;
      this->push_rx_staging_byte_(data);
    }
  }

  this->publish_rx_staging_used_();
  this->drain_rx_staging_();

  uint8_t queue_depth = (this->buffer_index_write_ + PYLONTECH_NUM_BUFFERS - this->buffer_index_read_) %
                        PYLONTECH_NUM_BUFFERS;
  uint8_t process_limit = queue_depth >= 16 ? 4 : 2;
  uint8_t processed = 0;
  while (this->buffer_index_read_ != this->buffer_index_write_ && processed < process_limit) {
    const auto &queued_line = this->buffer_[this->buffer_index_read_];
    this->process_line_(queued_line);
    this->buffer_[this->buffer_index_read_].clear();
    this->buffer_index_read_ = (this->buffer_index_read_ + 1) % PYLONTECH_NUM_BUFFERS;
    processed++;
  }
}

void PylontechComponent::process_line_(const PylontechBuffer &line) {
  auto dispatch_record = [this](const char *data, size_t length) {
    size_t first = 0;
    while (first < length && (data[first] == ' ' || data[first] == '\t' || data[first] == '\r' || data[first] == '\n')) {
      first++;
    }
    if (first >= length) {
      return;
    }
    size_t last = length;
    while (last > first && (data[last - 1] == ' ' || data[last - 1] == '\t' || data[last - 1] == '\r' || data[last - 1] == '\n')) {
      last--;
    }
    this->dispatch_line_(std::string(data + first, last - first));
  };

  size_t start = 0;
  for (size_t i = 0; i < line.size(); i++) {
    const char c = line[i];
    if (c == '\r' || c == '\n') {
      if (i > start) {
        dispatch_record(line.data() + start, i - start);
      }
      start = i + 1;
    }
  }
  if (start < line.size()) {
    dispatch_record(line.data() + start, line.size() - start);
  }
}

void PylontechComponent::dispatch_line_(const std::string &line) {
  ESP_LOGV(TAG, "RX: %s", line.c_str());
  if (this->process_console_control_line_(line)) {
    return;
  }
  if (this->pending_tx_command_active_ && !this->response_capture_command_.empty())
    return;
  this->append_response_capture_line_(line);
  if (line.find("Unknown command") != std::string::npos) {
    char error[128];
    std::string rejected;
    const bool pwrsys_rejected = this->response_capture_command_ == "pwrsys" && this->pending_pwr_after_pwrsys_;
    if (this->expected_echo_rejected_(line, &rejected)) {
      char rejected_hex[64];
      char expected_hex[64];
      format_ascii_hex(rejected, rejected_hex, sizeof(rejected_hex));
      format_ascii_hex(this->expected_command_echo_, expected_hex, sizeof(expected_hex));
      ESP_LOGW(TAG, "Unknown command echo: rejected='%s' len=%u hex=%s expected='%s' len=%u hex=%s", rejected.c_str(),
               static_cast<unsigned>(rejected.size()), rejected_hex, this->expected_command_echo_.c_str(),
               static_cast<unsigned>(this->expected_command_echo_.size()), expected_hex);
      std::snprintf(error, sizeof(error), "Unknown command: '%s' expected '%s'", rejected.c_str(),
                    this->expected_command_echo_.c_str());
    } else if (this->diagnostic_active_command_ != nullptr && this->diagnostic_active_address_ > 0) {
      std::snprintf(error, sizeof(error), "Unknown command: %s %u", this->diagnostic_active_command_,
                    this->diagnostic_active_address_);
    } else if (this->diagnostic_active_command_ != nullptr) {
      std::snprintf(error, sizeof(error), "Unknown command: %s", this->diagnostic_active_command_);
    } else if (!this->response_capture_command_.empty()) {
      std::snprintf(error, sizeof(error), "Unknown command: %s", this->response_capture_command_.c_str());
    } else {
      std::snprintf(error, sizeof(error), "Unknown command");
    }
    if (this->response_capture_command_ == "pwr") {
      this->clear_response_capture_(error);
      return;
    }
    this->fail_diagnostic_command_(error);
    if (pwrsys_rejected) {
      if (this->has_observed_role_ && this->observed_role_ == PYLONTECH_ROLE_MASTER) {
        ESP_LOGW(TAG, "PWRSYS rejected on an observed master; queuing login debug recovery");
        this->schedule_pwrsys_login_debug_recovery_("unknown command");
      } else {
        ESP_LOGV(TAG, "PWRSYS rejected before role confirmation; probing PWR to classify role");
        this->schedule_pwr_probe_after_pwrsys_failure_("unknown command");
      }
      return;
    }
  }

  if (this->process_info_line_(line)) {
    return;
  }

  if (this->process_getpwr_line_(line)) {
    return;
  }

  if (this->process_stat_line_(line)) {
    return;
  }

  if (this->process_bat_line_(line)) {
    return;
  }

  if (this->process_soh_line_(line)) {
    return;
  }

  const bool processing_pwr = this->response_capture_command_ == "pwr";

  if (this->is_slave_mode()) {
    if (processing_pwr && this->looks_like_slave_power_line_(line)) {
      this->observe_role_(PYLONTECH_ROLE_SLAVE);
      this->process_slave_power_line_(line);
      return;
    }
    PylontechPowerLine detected_master_line;
    if (processing_pwr && this->parse_master_power_line_(line, &detected_master_line)) {
      this->observe_role_(PYLONTECH_ROLE_MASTER);
      return;
    }
    return;
  }

  if (this->response_capture_command_ == "pwrsys" && this->process_system_line_(line)) {
    this->observe_role_(PYLONTECH_ROLE_MASTER);
    return;
  }

  if (processing_pwr && this->looks_like_slave_power_line_(line)) {
    this->observe_role_(PYLONTECH_ROLE_SLAVE);
    this->process_slave_power_line_(line);
    return;
  }

  if (!processing_pwr)
    return;
  PylontechPowerLine power_line;
  if (!this->parse_master_power_line_(line, &power_line)) {
    ESP_LOGVV(TAG, "RX ignored: not a pwr data row");
    return;
  }
  this->observe_role_(PYLONTECH_ROLE_MASTER);
  this->update_pwr_aggregates_(power_line);

  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == power_line.battery_address) {
      ESP_LOGV(TAG, "RX parsed row for declared battery %d", power_line.battery_address);
      battery->publish_power_line(power_line);
      published = true;
    }
  }

  if (!published) {
    ESP_LOGV(TAG, "RX parsed row for battery %d, but no sensor block is declared for it",
             power_line.battery_address);
  }
}

bool PylontechComponent::parse_master_power_line_(const std::string &line, PylontechPowerLine *out) {
  const char *start = line.c_str();
  while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
    start++;
  }
  if (*start < '0' || *start > '9') {
    return false;
  }

  *out = PylontechPowerLine{};

  char base_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char voltage_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char current_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char temperature_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char battery_voltage_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char battery_temperature_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char mos_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char system_alarm_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char indices[4][PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};

  int parsed = std::sscanf(
      start, "%d %d %d %d %d %15s %d %15s %d %15s %d %15s %15s %15s %15s %15s %d%%",
      &out->battery_address, &out->voltage_mv, &out->current_ma, &out->temperature_mc,
      &out->temperature_low_mc, indices[0], &out->temperature_high_mc, indices[1], &out->voltage_low_mv,
      indices[2], &out->voltage_high_mv, indices[3], base_state, voltage_state, current_state,
      temperature_state, &out->soc_percent);

  if (parsed >= 17) {
    out->has_extrema_indices = true;
    int *destinations[] = {&out->temperature_low_index, &out->temperature_high_index,
                           &out->voltage_low_index, &out->voltage_high_index};
    for (size_t i = 0; i < 4; ++i) {
      int index;
      // Indexed PWR uses zero-based cell rows (verified against US5000 BAT).
      // Match the existing one-based BAT, SOH and GETPWR entity convention.
      // Reject placeholders, non-integer tokens and out-of-range row IDs.
      if (std::strspn(indices[i], "0123456789") == std::strlen(indices[i]) &&
          read_console_int(indices[i], index) && index >= 0 && index < PYLONTECH_MAX_CELLS)
        *destinations[i] = index + 1;
    }
  } else {
    *out = PylontechPowerLine{};
    parsed = std::sscanf(start, "%d %d %d %d %d %d %d %d %15s %15s %15s %15s %d%%",
                         &out->battery_address, &out->voltage_mv, &out->current_ma, &out->temperature_mc,
                         &out->temperature_low_mc, &out->temperature_high_mc, &out->voltage_low_mv,
                         &out->voltage_high_mv, base_state, voltage_state, current_state, temperature_state,
                         &out->soc_percent);
  }

  if (parsed < 13) {
    ESP_LOGV(TAG, "Not a complete Pylontech pwr row: parsed %d fields from: %s", parsed, start);
    return false;
  }

  out->base_state = base_state;
  out->voltage_state = voltage_state;
  out->current_state = current_state;
  out->temperature_state = temperature_state;

  const char *tail = std::strchr(start, '%');
  if (tail != nullptr) {
    tail++;
    char tokens[9][PYLONTECH_TEXT_SENSOR_MAX_LEN]{};
    uint8_t token_count = 0;
    while (*tail != '\0' && token_count < 9) {
      while (*tail == ' ' || *tail == '\t' || *tail == '\r' || *tail == '\n')
        tail++;
      if (*tail == '\0')
        break;
      uint8_t length = 0;
      while (*tail != '\0' && *tail != ' ' && *tail != '\t' && *tail != '\r' && *tail != '\n') {
        if (length + 1 < PYLONTECH_TEXT_SENSOR_MAX_LEN)
          tokens[token_count][length++] = *tail;
        tail++;
      }
      tokens[token_count][length] = '\0';
      token_count++;
    }

    int date_index = -1;
    for (uint8_t index = 0; index + 1 < token_count; index++) {
      if (std::strchr(tokens[index], '-') != nullptr && std::strchr(tokens[index + 1], ':') != nullptr) {
        date_index = index;
        break;
      }
    }
    const int state_index = date_index + 2;
    if (date_index >= 0 && state_index + 1 < token_count) {
      std::strncpy(battery_voltage_state, tokens[state_index], sizeof(battery_voltage_state) - 1);
      std::strncpy(battery_temperature_state, tokens[state_index + 1], sizeof(battery_temperature_state) - 1);
      out->battery_voltage_state = battery_voltage_state;
      out->battery_temperature_state = battery_temperature_state;
    }
    if (date_index >= 0 && state_index + 2 < token_count) {
      char *end = nullptr;
      const long mos_temperature = std::strtol(tokens[state_index + 2], &end, 10);
      if (end != tokens[state_index + 2] && *end == '\0') {
        out->mos_temperature_mc = static_cast<int>(mos_temperature);
        out->has_mos_temperature = true;
      }
    }
    if (date_index >= 0 && state_index + 3 < token_count) {
      std::strncpy(mos_state, tokens[state_index + 3], sizeof(mos_state) - 1);
      out->mos_state = mos_state;
    }
    if (date_index >= 0 && state_index + 4 < token_count) {
      std::strncpy(system_alarm_state, tokens[state_index + 4], sizeof(system_alarm_state) - 1);
      out->system_alarm_state = system_alarm_state;
    }
  }

  ESP_LOGV(TAG,
           "Parsed pwr row: bat=%d format=%s volt=%dmV curr=%dmA temp=%dmC coulomb=%d%% "
           "states=%s/%s/%s/%s/%s",
           out->battery_address, out->has_extrema_indices ? "indexed" : "legacy", out->voltage_mv,
           out->current_ma, out->temperature_mc,
           out->soc_percent, out->base_state.c_str(), out->voltage_state.c_str(),
           out->current_state.c_str(), out->temperature_state.c_str(), out->system_alarm_state.c_str());

  return out->battery_address > 0 && out->voltage_mv > 0 && !equals_ignore_case(out->base_state, "Absent");
}

bool PylontechComponent::process_system_line_(const std::string &line) {
  std::string key;
  std::string value;
  if (!this->extract_key_value_(line, &key, &value)) {
    const std::string marker = "System is";
    size_t pos = line.find(marker);
    if (pos == std::string::npos) {
      return false;
    }
    key = marker;
    value = line.substr(pos + marker.length());
    const char *whitespace = " :\t\r\n";
    size_t first = value.find_first_not_of(whitespace);
    value = first == std::string::npos ? "" : value.substr(first);
    size_t last = value.find_last_not_of(" \t\r\n");
    if (last != std::string::npos) {
      value = value.substr(0, last + 1);
    }
  }

  if (key == "System is") {
    ESP_LOGV(TAG, "Parsed pwrsys field: system_status=%s", value.c_str());
    publish_text_if_changed(this->system_status_text_sensor_, value);
    return true;
  }
  if (key == "Total Num") {
    float total = console_number(value);
    ESP_LOGV(TAG, "Parsed pwrsys field: total_num=%.0f", total);
    publish_sensor_if_changed(this->total_num_sensor_, total);
    return true;
  }
  if (key == "Present Num") {
    float present = console_number(value);
    ESP_LOGV(TAG, "Parsed pwrsys field: present_num=%.0f", present);
    publish_sensor_if_changed(this->present_num_sensor_, present);
    return true;
  }
  if (key == "Sleep Num") {
    float sleep = console_number(value);
    ESP_LOGV(TAG, "Parsed pwrsys field: sleep_num=%.0f", sleep);
    publish_sensor_if_changed(this->sleep_num_sensor_, sleep);
    return true;
  }
  if (key == "System Volt") {
    float voltage = console_number(value) / 1000.0f;
    this->latest_system_voltage_v_ = voltage;
    ESP_LOGV(TAG, "Parsed pwrsys field: system_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->system_voltage_sensor_, voltage);
    return true;
  }
  if (key == "System Curr") {
    float current = console_number(value) / 1000.0f;
    this->latest_system_current_a_ = current;
    ESP_LOGV(TAG, "Parsed pwrsys field: system_current=%.3fA", current);
    publish_sensor_if_changed(this->system_current_sensor_, current);
    return true;
  }
  if (key == "System RC") {
    float rc = console_number(value) / 1000.0f;
    this->latest_system_rc_ah_ = rc;
    ESP_LOGV(TAG, "Parsed pwrsys field: system_rc=%.3fAh", rc);
    publish_sensor_if_changed(this->system_rc_sensor_, rc);
    return true;
  }
  if (key == "System FCC") {
    float fcc = console_number(value) / 1000.0f;
    this->latest_system_fcc_ah_ = fcc;
    ESP_LOGV(TAG, "Parsed pwrsys field: system_fcc=%.3fAh", fcc);
    publish_sensor_if_changed(this->system_fcc_sensor_, fcc);
    return true;
  }
  if (key == "System SOC") {
    float soc = console_number(value);
    ESP_LOGV(TAG, "Parsed pwrsys field: system_soc=%.0f%%", soc);
    publish_sensor_if_changed(this->system_soc_sensor_, soc);
    return true;
  }
  if (key == "System SOH") {
    float soh = console_number(value);
    ESP_LOGV(TAG, "Parsed pwrsys field: system_soh=%.0f%%", soh);
    publish_sensor_if_changed(this->system_soh_sensor_, soh);
    return true;
  }
  if (key == "Highest voltage") {
    float voltage = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: highest_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->highest_voltage_sensor_, voltage);
    return true;
  }
  if (key == "Average voltage") {
    float voltage = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: average_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->average_voltage_sensor_, voltage);
    return true;
  }
  if (key == "Lowest voltage") {
    float voltage = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: lowest_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->lowest_voltage_sensor_, voltage);
    return true;
  }
  if (key == "Highest temperature") {
    float temperature = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: highest_temperature=%.1fC", temperature);
    publish_sensor_if_changed(this->highest_temperature_sensor_, temperature);
    return true;
  }
  if (key == "Average temperature") {
    float temperature = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: average_temperature=%.1fC", temperature);
    publish_sensor_if_changed(this->average_temperature_sensor_, temperature);
    return true;
  }
  if (key == "Lowest temperature") {
    float temperature = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: lowest_temperature=%.1fC", temperature);
    publish_sensor_if_changed(this->lowest_temperature_sensor_, temperature);
    return true;
  }
  if (key == "Recommend chg voltage") {
    float voltage = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: recommend_charge_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->recommend_charge_voltage_sensor_, voltage);
    return true;
  }
  if (key == "Recommend dsg voltage") {
    float voltage = std::abs(console_number(value)) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: recommend_discharge_voltage=%.3fV", voltage);
    publish_sensor_if_changed(this->recommend_discharge_voltage_sensor_, voltage);
    return true;
  }
  if (key == "Recommend chg current") {
    float current = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: recommend_charge_current=%.3fA", current);
    publish_sensor_if_changed(this->recommend_charge_current_sensor_, current);
    return true;
  }
  if (key == "Recommend dsg current") {
    float current = std::abs(console_number(value)) / 1000.0f;
    ESP_LOGV(TAG, "Parsed pwrsys field: recommend_discharge_current=%.3fA", current);
    publish_sensor_if_changed(this->recommend_discharge_current_sensor_, current);
    return true;
  }

  return false;
}

bool PylontechComponent::process_info_byte_(uint8_t data) {
  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  if (this->wants_info_response_(this->active_info_address_)) {
    if (this->info_full_response_buffer_.length() < PYLONTECH_MAX_INFO_RESPONSE_LENGTH) {
      this->info_full_response_buffer_ += static_cast<char>(data);
    } else {
      this->info_response_truncated_ = true;
    }
  }

  if (data == '\r' || data == '\n') {
    std::string line = trim(std::string(this->info_response_buffer_.data(), this->info_response_buffer_.size()));
    this->info_response_buffer_.clear();
    if (line.empty()) {
      return true;
    }

    ESP_LOGV(TAG, "INFO RX line parser v4 battery %u: %s", this->active_info_address_, line.c_str());
    if (this->process_console_control_line_(line)) {
      return true;
    }
    if (line == "Command completed successfully") {
      uint8_t completed_address = this->active_info_address_;
      this->complete_diagnostic_command_("INFO", completed_address);
      this->publish_info_response_();
      ESP_LOGV(TAG, "Info response complete for battery %u", completed_address);
      this->active_info_address_ = 0;
      if (this->next_info_address_ != 0) {
        uint8_t next_address = this->next_info_address_;
        this->next_info_address_ = this->next_battery_address_(next_address);
        this->defer_until_prompt_([this, next_address]() { this->send_info_for_address_(next_address); });
      } else {
        this->defer_until_prompt_([this]() {
          this->cancel_timeout("clear_info_context");
          this->info_busy_until_ms_ = 0;
          this->clear_info_context_();
        });
      }
      return true;
    }

    this->process_info_line_(line);
    return true;
  }

  this->info_response_buffer_ += static_cast<char>(data);
  if (this->info_response_buffer_.length() >= PYLONTECH_MAX_LINE_LENGTH) {
    ESP_LOGW(TAG, "Info line too long for battery %u, dropping partial line", this->active_info_address_);
    this->info_response_buffer_.clear();
  }
  return true;
}

bool PylontechComponent::process_info_line_(const std::string &line) {
  if (this->active_info_address_ == 0) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  auto normalize_key = [&trim](const std::string &text) {
    std::string normalized;
    bool previous_space = false;
    for (unsigned char c : trim(text)) {
      if (c == ' ' || c == '\t') {
        if (!normalized.empty() && !previous_space) {
          normalized += ' ';
        }
        previous_space = true;
      } else {
        normalized += static_cast<char>(std::tolower(c));
        previous_space = false;
      }
    }
    return trim(normalized);
  };

  std::string key;
  std::string value;
  if (!this->extract_key_value_(line, &key, &value)) {
    ESP_LOGV(TAG, "INFO ignored battery %u: %s", this->active_info_address_, line.c_str());
    return true;
  }

  std::string normalized_key = normalize_key(key);
  ESP_LOGV(TAG, "INFO field battery %u: key='%s' value='%s'", this->active_info_address_, key.c_str(),
           value.c_str());

  if (normalized_key == "device address") {
    const float reported_address = console_number(value);
    if (!std::isnan(reported_address) && reported_address != this->active_info_address_) {
      ESP_LOGW(TAG, "INFO address mismatch: requested battery %u, response reports %d", this->active_info_address_,
               static_cast<int>(reported_address));
    }
    this->publish_info_number_(&PylontechBattery::publish_device_address, reported_address);
  } else if (normalized_key == "cell number") {
    this->publish_info_number_(&PylontechBattery::publish_cell_number, console_number(value));
  } else if (normalized_key == "max charge curr") {
    const float current = console_number(value);
    this->publish_info_number_(&PylontechBattery::publish_max_charge_current, current >= 0 ? current / 1000.0f : NAN);
  } else if (normalized_key == "max dischg curr") {
    this->publish_info_number_(&PylontechBattery::publish_max_discharge_current,
                               std::abs(console_number(value)) / 1000.0f);
  } else if (normalized_key == "manufacturer" || normalized_key == "manufacture") {
    this->publish_info_text_(&PylontechBattery::publish_manufacturer, value);
  } else if (normalized_key == "device name") {
    this->publish_info_text_(&PylontechBattery::publish_device_name, value);
  } else if (normalized_key == "board version") {
    this->publish_info_text_(&PylontechBattery::publish_board_version, value);
  } else if (normalized_key == "board") {
    this->publish_info_text_(&PylontechBattery::publish_board, value);
  } else if (normalized_key == "main soft version" || normalized_key == "main software version") {
    this->publish_info_text_(&PylontechBattery::publish_main_soft_version, value);
  } else if (normalized_key == "soft version") {
    this->publish_info_text_(&PylontechBattery::publish_soft_version, value);
  } else if (normalized_key == "boot version") {
    this->publish_info_text_(&PylontechBattery::publish_boot_version, value);
  } else if (normalized_key == "comm version") {
    this->publish_info_text_(&PylontechBattery::publish_comm_version, value);
  } else if (normalized_key == "release date") {
    this->publish_info_text_(&PylontechBattery::publish_release_date, value);
  } else if (normalized_key == "barcode") {
    this->publish_info_text_(&PylontechBattery::publish_barcode, value);
  } else if (normalized_key == "specification") {
    this->publish_info_text_(&PylontechBattery::publish_specification, value);
    float capacity = NAN;
    const char *cursor = value.c_str();
    while (*cursor != '\0') {
      char *end = nullptr;
      const float candidate = std::strtof(cursor, &end);
      if (end == cursor) {
        cursor++;
        continue;
      }
      while (std::isspace(static_cast<unsigned char>(*end)))
        end++;
      if (candidate > 0.0f && (end[0] == 'A' || end[0] == 'a') && (end[1] == 'H' || end[1] == 'h')) {
        capacity = candidate;
        break;
      }
      cursor = end;
    }
    this->publish_info_number_(&PylontechBattery::publish_battery_capacity, capacity);
  } else if (normalized_key == "eponport rate" || normalized_key == "epon port rate") {
    this->publish_info_text_(&PylontechBattery::publish_epon_port_rate, value);
  } else if (normalized_key == "console port rate") {
    this->publish_info_text_(&PylontechBattery::publish_console_port_rate, value);
  } else {
    ESP_LOGV(TAG, "INFO unhandled field battery %u: key='%s' value='%s'", this->active_info_address_, key.c_str(),
             value.c_str());
  }

  return true;
}

bool PylontechComponent::expected_echo_rejected_(const std::string &line, std::string *rejected) const {
  size_t quote_start = line.find('\'');
  size_t quote_end = quote_start == std::string::npos ? std::string::npos : line.find('\'', quote_start + 1);
  if (quote_start == std::string::npos || quote_end == std::string::npos) {
    return false;
  }
  if (rejected != nullptr) {
    *rejected = line.substr(quote_start + 1, quote_end - quote_start - 1);
  }
  return !this->expected_command_echo_.empty();
}

bool PylontechComponent::process_getpwr_line_(const std::string &line) {
  if (this->active_getpwr_address_ == 0) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  std::string cleaned = trim(line);
  if (cleaned.empty()) {
    return true;
  }
  if (this->wants_getpwr_response_(this->active_getpwr_address_)) {
    this->append_limited_response_(&this->getpwr_response_buffer_, &this->getpwr_response_truncated_, cleaned);
  }

  if (cleaned == "Command completed successfully") {
    uint8_t completed_address = this->active_getpwr_address_;
    this->complete_diagnostic_command_("GETPWR", completed_address);
    if (this->wants_getpwr_response_(this->active_getpwr_address_)) {
      this->publish_getpwr_tail_from_response_();
    }
    this->publish_getpwr_response_();
    if (this->active_getpwr_cell_voltage_count_ >= 2) {
      this->publish_getpwr_cell_voltage_delta_(
          (this->active_getpwr_cell_voltage_max_mv_ - this->active_getpwr_cell_voltage_min_mv_) / 1000.0f);
    }
    for (auto *battery : this->batteries_) {
      if (battery == nullptr || battery->address() != completed_address)
        continue;
      if (this->active_getpwr_cell_voltage_count_ > 0) {
        battery->publish_getpwr_cell_extrema(this->active_getpwr_cell_voltage_min_mv_ / 1000.0f,
                                             this->active_getpwr_cell_voltage_min_index_,
                                             this->active_getpwr_cell_voltage_max_mv_ / 1000.0f,
                                             this->active_getpwr_cell_voltage_max_index_);
      }
      if (this->active_getpwr_cell_temperature_count_ > 0) {
        battery->publish_getpwr_cell_temperature_extrema(
            this->active_getpwr_cell_temperature_min_mc_ / 1000.0f,
            this->active_getpwr_cell_temperature_min_index_,
            this->active_getpwr_cell_temperature_max_mc_ / 1000.0f,
            this->active_getpwr_cell_temperature_max_index_);
      }
      battery->set_getpwr_extrema_indices(
          this->active_getpwr_cell_voltage_count_ > 0 ? this->active_getpwr_cell_voltage_min_index_ : -1,
          this->active_getpwr_cell_voltage_count_ > 0 ? this->active_getpwr_cell_voltage_max_index_ : -1,
          this->active_getpwr_cell_temperature_count_ > 0 ? this->active_getpwr_cell_temperature_min_index_ : -1,
          this->active_getpwr_cell_temperature_count_ > 0 ? this->active_getpwr_cell_temperature_max_index_ : -1);
    }
    ESP_LOGV(TAG, "Getpwr response complete for battery %u", completed_address);
    this->active_getpwr_address_ = 0;
    this->active_getpwr_cell_ = 0;
    this->active_getpwr_tail_published_ = false;
    this->active_getpwr_tail_pending_ = false;
    this->active_getpwr_tail_1_value_ = 0;
    this->active_getpwr_summary_field_count_ = 0;
    this->active_getpwr_cell_field_ = 0;
    this->active_getpwr_cell_voltage_mv_ = 0;
    this->active_getpwr_cell_temperature_mc_ = 0;
    this->active_getpwr_cell_voltage_state_.clear();
    this->active_getpwr_cell_temperature_state_.clear();
    if (this->next_getpwr_address_ != 0) {
      uint8_t next_address = this->next_getpwr_address_;
      this->next_getpwr_address_ = this->next_battery_address_(next_address);
      ESP_LOGV(TAG, "GETPWR sequence next battery: completed=%u next=%u", completed_address, next_address);
      this->defer_until_prompt_([this, next_address]() { this->send_getpwr_for_address_(next_address); });
    } else {
      if (this->system_getpwr_extrema_valid_) {
        this->publish_sensor_if_changed(this->system_cell_voltage_min_sensor_,
                                        this->system_getpwr_cell_voltage_min_mv_ / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_voltage_max_sensor_,
                                        this->system_getpwr_cell_voltage_max_mv_ / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_voltage_delta_sensor_,
                                        (this->system_getpwr_cell_voltage_max_mv_ -
                                         this->system_getpwr_cell_voltage_min_mv_) / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_voltage_min_battery_sensor_,
                                        this->system_getpwr_voltage_min_battery_);
        this->publish_sensor_if_changed(this->system_cell_voltage_max_battery_sensor_,
                                        this->system_getpwr_voltage_max_battery_);
        this->publish_sensor_if_changed(this->system_cell_voltage_min_index_sensor_,
                                        this->system_getpwr_voltage_min_cell_);
        this->publish_sensor_if_changed(this->system_cell_voltage_max_index_sensor_,
                                        this->system_getpwr_voltage_max_cell_);
      }
      if (this->system_getpwr_temperature_valid_) {
        this->publish_sensor_if_changed(this->system_cell_temperature_min_sensor_,
                                        this->system_getpwr_cell_temperature_min_mc_ / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_temperature_max_sensor_,
                                        this->system_getpwr_cell_temperature_max_mc_ / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_temperature_delta_sensor_,
                                        (this->system_getpwr_cell_temperature_max_mc_ -
                                         this->system_getpwr_cell_temperature_min_mc_) / 1000.0f);
        this->publish_sensor_if_changed(this->system_cell_temperature_min_battery_sensor_,
                                        this->system_getpwr_temperature_min_battery_);
        this->publish_sensor_if_changed(this->system_cell_temperature_max_battery_sensor_,
                                        this->system_getpwr_temperature_max_battery_);
        this->publish_sensor_if_changed(this->system_cell_temperature_min_index_sensor_,
                                        this->system_getpwr_temperature_min_cell_);
        this->publish_sensor_if_changed(this->system_cell_temperature_max_index_sensor_,
                                        this->system_getpwr_temperature_max_cell_);
      }
      this->defer_until_prompt_([this]() {
        this->cancel_timeout("clear_getpwr_context");
        this->getpwr_busy_until_ms_ = 0;
        this->clear_getpwr_context_();
      });
    }
    return true;
  }

  const bool has_separator = cleaned.find('#') != std::string::npos;
  if (!has_separator) {
    ESP_LOGV(TAG, "GETPWR ignored battery %u: %s", this->active_getpwr_address_, cleaned.c_str());
    return true;
  }

  std::string field;
  field.reserve(24);
  const bool single_field = std::count(cleaned.begin(), cleaned.end(), '#') == 1 && cleaned.back() == '#';
  bool saw_summary = this->active_getpwr_summary_field_count_ >= 8;

  auto publish_cell = [this](int voltage_mv, int temperature_mc, bool has_temperature,
                             const std::string &voltage_state, const std::string &temperature_state) {
    if (this->active_getpwr_cell_ >= PYLONTECH_MAX_CELLS)
      return;
    this->active_getpwr_cell_++;
    if (voltage_mv < 0 || voltage_mv > 4500)
      return;
    if (this->active_getpwr_cell_voltage_count_ == 0) {
      this->active_getpwr_cell_voltage_min_mv_ = voltage_mv;
      this->active_getpwr_cell_voltage_max_mv_ = voltage_mv;
      this->active_getpwr_cell_voltage_min_index_ = this->active_getpwr_cell_;
      this->active_getpwr_cell_voltage_max_index_ = this->active_getpwr_cell_;
    } else {
      if (voltage_mv < this->active_getpwr_cell_voltage_min_mv_) {
        this->active_getpwr_cell_voltage_min_mv_ = voltage_mv;
        this->active_getpwr_cell_voltage_min_index_ = this->active_getpwr_cell_;
      }
      if (voltage_mv > this->active_getpwr_cell_voltage_max_mv_) {
        this->active_getpwr_cell_voltage_max_mv_ = voltage_mv;
        this->active_getpwr_cell_voltage_max_index_ = this->active_getpwr_cell_;
      }
    }
    this->active_getpwr_cell_voltage_count_++;
    if (!this->system_getpwr_extrema_valid_ || voltage_mv < this->system_getpwr_cell_voltage_min_mv_) {
      this->system_getpwr_cell_voltage_min_mv_ = voltage_mv;
      this->system_getpwr_voltage_min_battery_ = this->active_getpwr_address_;
      this->system_getpwr_voltage_min_cell_ = this->active_getpwr_cell_;
    }
    if (!this->system_getpwr_extrema_valid_ || voltage_mv > this->system_getpwr_cell_voltage_max_mv_) {
      this->system_getpwr_cell_voltage_max_mv_ = voltage_mv;
      this->system_getpwr_voltage_max_battery_ = this->active_getpwr_address_;
      this->system_getpwr_voltage_max_cell_ = this->active_getpwr_cell_;
    }
    this->system_getpwr_extrema_valid_ = true;
    if (has_temperature) {
      if (this->active_getpwr_cell_temperature_count_ == 0) {
        this->active_getpwr_cell_temperature_min_mc_ = temperature_mc;
        this->active_getpwr_cell_temperature_max_mc_ = temperature_mc;
        this->active_getpwr_cell_temperature_min_index_ = this->active_getpwr_cell_;
        this->active_getpwr_cell_temperature_max_index_ = this->active_getpwr_cell_;
      } else {
        if (temperature_mc < this->active_getpwr_cell_temperature_min_mc_) {
          this->active_getpwr_cell_temperature_min_mc_ = temperature_mc;
          this->active_getpwr_cell_temperature_min_index_ = this->active_getpwr_cell_;
        }
        if (temperature_mc > this->active_getpwr_cell_temperature_max_mc_) {
          this->active_getpwr_cell_temperature_max_mc_ = temperature_mc;
          this->active_getpwr_cell_temperature_max_index_ = this->active_getpwr_cell_;
        }
      }
      this->active_getpwr_cell_temperature_count_++;
      if (!this->system_getpwr_temperature_valid_ || temperature_mc < this->system_getpwr_cell_temperature_min_mc_) {
        this->system_getpwr_cell_temperature_min_mc_ = temperature_mc;
        this->system_getpwr_temperature_min_battery_ = this->active_getpwr_address_;
        this->system_getpwr_temperature_min_cell_ = this->active_getpwr_cell_;
      }
      if (!this->system_getpwr_temperature_valid_ || temperature_mc > this->system_getpwr_cell_temperature_max_mc_) {
        this->system_getpwr_cell_temperature_max_mc_ = temperature_mc;
        this->system_getpwr_temperature_max_battery_ = this->active_getpwr_address_;
        this->system_getpwr_temperature_max_cell_ = this->active_getpwr_cell_;
      }
      this->system_getpwr_temperature_valid_ = true;
    }
    ESP_LOGV(TAG, "Parsed getpwr cell: battery=%u cell=%u voltage=%.3fV temperature=%.1fC states=%s/%s",
             this->active_getpwr_address_, this->active_getpwr_cell_, voltage_mv / 1000.0f,
             temperature_mc / 1000.0f, voltage_state.c_str(), temperature_state.c_str());
    this->publish_getpwr_cell_detail_(this->active_getpwr_cell_, voltage_mv, temperature_mc, has_temperature,
                                      voltage_state, temperature_state);
  };

  auto handle_field = [this, &trim, &saw_summary, &publish_cell, single_field](const std::string &raw_field) {
    std::string value = trim(raw_field);
    if (!saw_summary && this->active_getpwr_summary_field_count_ == 0) {
      int voltage_mv;
      const bool valid = read_console_int(value.c_str(), voltage_mv);
      const bool plausible_cell = valid && voltage_mv >= 2000 && voltage_mv <= 4500;
      if (single_field && (plausible_cell || this->active_getpwr_cell_ > 0)) {
        publish_cell(plausible_cell ? voltage_mv : -1, 0, false, "", "");
        return;
      }
    }

    if (!saw_summary && this->active_getpwr_summary_field_count_ < 8) {
      this->active_getpwr_summary_fields_[this->active_getpwr_summary_field_count_++] = value;
      if (this->active_getpwr_summary_field_count_ == 8) {
        const float voltage_mv = console_number(this->active_getpwr_summary_fields_[0]);
        if (voltage_mv > 10000) {
          const float current_ma = console_number(this->active_getpwr_summary_fields_[1]);
          const float temperature_mc = console_number(this->active_getpwr_summary_fields_[2]);
          const float residual_ma = console_number(this->active_getpwr_summary_fields_[3]);
          ESP_LOGV(TAG,
                   "Parsed getpwr summary: battery=%u voltage=%.3fV current=%.3fA temperature=%.1fC residual=%.0fmAh",
                   this->active_getpwr_address_, voltage_mv / 1000.0f, current_ma / 1000.0f,
                   temperature_mc / 1000.0f, residual_ma);
          this->publish_getpwr_summary_(voltage_mv, current_ma, temperature_mc, residual_ma,
                                        this->active_getpwr_summary_fields_[4],
                                        this->active_getpwr_summary_fields_[5],
                                        this->active_getpwr_summary_fields_[6],
                                        this->active_getpwr_summary_fields_[7]);
          saw_summary = true;
        } else {
          this->active_getpwr_summary_field_count_ = 0;
        }
      }
      return;
    }

    if (this->active_getpwr_tail_pending_) {
      int tail_2_value;
      if (read_console_int(value.c_str(), tail_2_value))
        this->publish_getpwr_tail_(this->active_getpwr_tail_1_value_, tail_2_value);
      this->active_getpwr_tail_pending_ = false;
      return;
    }

    if (this->active_getpwr_cell_field_ == 0) {
      int candidate;
      const bool valid = read_console_int(value.c_str(), candidate);
      if (single_field && valid && (candidate < 2000 || candidate > 4500)) {
        this->active_getpwr_tail_1_value_ = candidate;
        this->active_getpwr_tail_pending_ = true;
        return;
      }
      this->active_getpwr_cell_voltage_mv_ = valid ? candidate : -1;
      this->active_getpwr_cell_temperature_mc_ = 0;
      this->active_getpwr_cell_has_temperature_ = false;
      this->active_getpwr_cell_voltage_state_.clear();
      this->active_getpwr_cell_temperature_state_.clear();
      this->active_getpwr_cell_field_ = 1;
      return;
    }
    if (this->active_getpwr_cell_field_ == 1) {
      this->active_getpwr_cell_has_temperature_ =
          read_console_int(value.c_str(), this->active_getpwr_cell_temperature_mc_);
      this->active_getpwr_cell_field_ = 2;
      return;
    }
    if (this->active_getpwr_cell_field_ == 2) {
      this->active_getpwr_cell_voltage_state_ = value;
      this->active_getpwr_cell_field_ = 3;
      return;
    }

    this->active_getpwr_cell_temperature_state_ = value;
    publish_cell(this->active_getpwr_cell_voltage_mv_, this->active_getpwr_cell_temperature_mc_,
                 this->active_getpwr_cell_has_temperature_,
                 this->active_getpwr_cell_voltage_state_, this->active_getpwr_cell_temperature_state_);
    this->active_getpwr_cell_field_ = 0;
  };

  for (char c : cleaned) {
    if (c == '#') {
      handle_field(field);
      field.clear();
    } else {
      field += c;
    }
  }
  if (!trim(field).empty())
    handle_field(field);
  return true;
}

bool PylontechComponent::process_stat_line_(const std::string &line) {
  if (this->active_stat_address_ == 0) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  std::string cleaned = trim(line);
  if (cleaned.empty()) {
    return true;
  }
  ESP_LOGV(TAG, "STAT RX battery %u: %s", this->active_stat_address_, cleaned.c_str());

  if (this->wants_stat_response_(this->active_stat_address_)) {
    this->append_limited_response_(&this->stat_response_buffer_, &this->stat_response_truncated_, cleaned);
  }

  if (cleaned == "Command completed successfully") {
    uint8_t completed_address = this->active_stat_address_;
    this->complete_diagnostic_command_("STAT", completed_address);
    this->publish_stat_response_();
    ESP_LOGV(TAG, "STAT response complete for battery %u", completed_address);
    this->active_stat_address_ = 0;
    if (this->next_stat_address_ != 0) {
      uint8_t next_address = this->next_stat_address_;
      this->next_stat_address_ = this->next_battery_address_(next_address);
      ESP_LOGV(TAG, "STAT sequence next battery: completed=%u next=%u", completed_address, next_address);
      this->defer_until_prompt_([this, next_address]() { this->send_stat_for_address_(next_address); });
    } else {
      this->defer_until_prompt_([this]() {
        this->cancel_timeout("clear_stat_context");
        this->stat_busy_until_ms_ = 0;
        this->clear_stat_context_();
      });
    }
    return true;
  }

  struct StatField {
    const char *key;
    uint8_t field;
    float scale;
  };
  static const StatField STAT_FIELDS[] = {
      {"Device address", 0, 1.0f},   {"Data Items", 1, 1.0f},       {"HisData Items", 2, 1.0f},
      {"Charge Cnt.", 3, 1.0f},      {"Discharge Cnt.", 4, 1.0f},   {"Charge Times", 5, 1.0f},
      {"Status Cnt.", 6, 1.0f},      {"Idle Times", 7, 1.0f},       {"COC Times", 8, 1.0f},
      {"COC2 Times", 9, 1.0f},       {"DOC Times", 10, 1.0f},       {"DOC2 Times", 11, 1.0f},
      {"COCA Times", 12, 1.0f},      {"DOCA Times", 13, 1.0f},      {"SC Times", 14, 1.0f},
      {"Bat OV Times", 15, 1.0f},    {"Bat HV Times", 16, 1.0f},    {"Bat LV Times", 17, 1.0f},
      {"Bat UV Times", 18, 1.0f},    {"Bat SLP Times", 19, 1.0f},   {"Pwr OV Times", 20, 1.0f},
      {"Pwr HV Times", 21, 1.0f},    {"Pwr LV Times", 22, 1.0f},    {"Pwr UV Times", 23, 1.0f},
      {"Pwr SLP Times", 24, 1.0f},   {"COT Times", 25, 1.0f},       {"CUT Times", 26, 1.0f},
      {"DOT Times", 27, 1.0f},       {"DUT Times", 28, 1.0f},       {"CHT Times", 29, 1.0f},
      {"CLT Times", 30, 1.0f},       {"DHT Times", 31, 1.0f},       {"DLT Times", 32, 1.0f},
      {"Shut Times", 33, 1.0f},      {"Reset Times", 34, 1.0f},     {"RV Times", 35, 1.0f},
      {"Input OV Times", 36, 1.0f},  {"SOH Times", 37, 1.0f},       {"BMICERR Times", 38, 1.0f},
      {"CYCLE Times", 39, 1.0f},     {"SOH", 40, 1.0f},             {"Pwr Percent", 41, 1.0f},
      {"Pwr Coulomb", 42, 3600000.0f}, {"Dsg Cap", 43, 3600000.0f}, {"HT@0.5C Cnt", 44, 1.0f},
      {"LT@0.5C Cnt", 45, 1.0f},     {"HT Cnt", 46, 1.0f},          {"LT Cnt", 47, 1.0f},
      {"LV Cnt", 48, 1.0f},          {"LifeWarn Times", 49, 1.0f},  {"LifeAlarm Times", 50, 1.0f},
      {"MiscData Items", 51, 1.0f},
  };

  auto publish_field = [this](const StatField &field, float parsed) {
    float published = field.scale == 1.0f ? parsed : parsed / field.scale;
    ESP_LOGV(TAG, "STAT parsed battery=%u key='%s' value=%.3f", this->active_stat_address_, field.key, published);
    this->publish_stat_field_(field.field, published);
    if (std::strcmp(field.key, "CYCLE Times") == 0) {
      this->publish_stat_number_(&PylontechBattery::publish_stat_cycle_count, published);
    } else if (std::strcmp(field.key, "Pwr Coulomb") == 0) {
      this->publish_stat_number_(&PylontechBattery::publish_stat_coulomb, published);
    }
  };

  std::string exact_key;
  std::string exact_value;
  if (!this->extract_key_value_(cleaned, &exact_key, &exact_value) && cleaned.rfind("Device address", 0) == 0) {
    exact_key = "Device address";
    exact_value = cleaned.substr(std::strlen("Device address"));
  }
  if (!exact_key.empty()) {
    for (const auto &field : STAT_FIELDS) {
      if (exact_key == field.key) {
        publish_field(field, console_number(exact_value));
        return true;
      }
    }
  }

  bool parsed_any = false;
  for (const auto &field : STAT_FIELDS) {
    const size_t key_length = std::strlen(field.key);
    size_t search_from = 0;
    while (search_from < cleaned.length()) {
      size_t pos = cleaned.find(field.key, search_from);
      if (pos == std::string::npos) {
        break;
      }

      size_t value_pos = pos + key_length;
      while (value_pos < cleaned.length() && (cleaned[value_pos] == ' ' || cleaned[value_pos] == '\t')) {
        value_pos++;
      }
      if (value_pos < cleaned.length() && cleaned[value_pos] == ':') {
        value_pos++;
        while (value_pos < cleaned.length() && (cleaned[value_pos] == ' ' || cleaned[value_pos] == '\t')) {
          value_pos++;
        }
      }

      // Reject partial matches such as "SOH" inside "SOH Times".
      if (value_pos >= cleaned.length() ||
          (cleaned[value_pos] != '-' && (cleaned[value_pos] < '0' || cleaned[value_pos] > '9'))) {
        search_from = pos + key_length;
        continue;
      }

      char *end = nullptr;
      const long parsed = std::strtol(cleaned.c_str() + value_pos, &end, 10);
      if (end == cleaned.c_str() + value_pos)
        break;
      publish_field(field, parsed);
      parsed_any = true;
      break;
    }
  }

  if (parsed_any) {
    return true;
  }

  std::string key;
  std::string value;
  if (this->extract_key_value_(cleaned, &key, &value) && key == "Coulomb") {
    float coulomb = console_number(value) / 3600000.0f;
    ESP_LOGV(TAG, "STAT parsed battery=%u key='%s' value=%.3f", this->active_stat_address_, key.c_str(), coulomb);
    this->publish_stat_number_(&PylontechBattery::publish_stat_coulomb, coulomb);
    return true;
  }

  return true;
}

bool PylontechComponent::process_bat_line_(const std::string &line) {
  if (this->active_bat_address_ == 0) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  std::string cleaned = trim(line);
  if (cleaned.empty()) {
    return true;
  }

  if (this->wants_bat_response_(this->active_bat_address_)) {
    this->append_limited_response_(&this->bat_response_buffer_, &this->bat_response_truncated_, cleaned);
  }

  if (cleaned == "Command completed successfully") {
    uint8_t completed_address = this->active_bat_address_;
    this->complete_diagnostic_command_("BAT", completed_address);
    this->publish_bat_response_();
    if (this->active_bat_cell_current_count_ >= 2) {
      this->publish_bat_cell_current_delta_(
          this->active_bat_cell_current_max_ma_ - this->active_bat_cell_current_min_ma_);
    }
    if (this->active_bat_balance_state_seen_) {
      for (auto *battery : this->batteries_) {
        if (battery != nullptr && battery->address() == completed_address)
          battery->publish_equalizing(this->active_bat_equalizing_);
      }
    }
    ESP_LOGV(TAG, "Bat response complete for battery %u", completed_address);
    this->active_bat_address_ = 0;
    if (this->next_bat_address_ != 0) {
      uint8_t next_address = this->next_bat_address_;
      this->next_bat_address_ = this->next_battery_address_(next_address);
      ESP_LOGV(TAG, "BAT sequence next battery: completed=%u next=%u", completed_address, next_address);
      this->defer_until_prompt_([this, next_address]() { this->send_bat_for_address_(next_address); });
    } else {
      this->defer_until_prompt_([this]() {
        this->cancel_timeout("clear_bat_context");
        this->bat_busy_until_ms_ = 0;
        this->clear_bat_context_();
      });
    }
    return true;
  }

  if (cleaned == "@" || cleaned == "$$" || cleaned.rfind("bat", 0) == 0 ||
      cleaned.find("Battery") != std::string::npos || cleaned.find("Volt") != std::string::npos ||
      cleaned.find("pylon") != std::string::npos) {
    ESP_LOGV(TAG, "BAT ignored battery %u: %s", this->active_bat_address_, cleaned.c_str());
    return true;
  }

  int row_index = 0;
  int voltage_mv = 0;
  int current_ma = 0;
  int temperature_mc = 0;
  int soc_percent = 0;
  int coulomb_mah = 0;
  char base_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char voltage_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char current_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char temperature_state[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char unit_or_balance[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  char balance[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  int parsed = std::sscanf(cleaned.c_str(), "%d %d %d %d %15s %15s %15s %15s %d%% %d %15s %15s", &row_index,
                           &voltage_mv, &current_ma, &temperature_mc, base_state, voltage_state, current_state,
                           temperature_state, &soc_percent, &coulomb_mah, unit_or_balance, balance);
  if (parsed < 10) {
    ESP_LOGV(TAG, "BAT ignored short row battery %u: %s", this->active_bat_address_, cleaned.c_str());
    return true;
  }

  if (row_index < 0 || row_index >= PYLONTECH_MAX_CELLS) {
    return true;
  }

  std::string balance_state;
  if (parsed >= 12) {
    balance_state = balance;
  } else if (parsed >= 11 && std::strcmp(unit_or_balance, "mAH") != 0 &&
             std::strcmp(unit_or_balance, "mAh") != 0 && std::strcmp(unit_or_balance, "mah") != 0) {
    balance_state = unit_or_balance;
  }
  if (!balance_state.empty() && balance_state != "-" && !equals_ignore_case(balance_state, "n/a")) {
    this->active_bat_balance_state_seen_ = true;
    if (!equals_ignore_case(balance_state, "N") && !state_is_normal(balance_state))
      this->active_bat_equalizing_ = true;
  }

  uint8_t cell = static_cast<uint8_t>(row_index + 1);
  if (this->active_bat_cell_current_count_ == 0) {
    this->active_bat_cell_current_min_ma_ = current_ma;
    this->active_bat_cell_current_max_ma_ = current_ma;
  } else {
    if (current_ma < this->active_bat_cell_current_min_ma_)
      this->active_bat_cell_current_min_ma_ = current_ma;
    if (current_ma > this->active_bat_cell_current_max_ma_)
      this->active_bat_cell_current_max_ma_ = current_ma;
  }
  this->active_bat_cell_current_count_++;
  ESP_LOGV(TAG,
           "Parsed bat cell: battery=%u cell=%u voltage=%.3fV current=%dmA temperature=%.1fC soc=%d%% "
           "coulomb=%dmAh states=%s/%s bal=%s",
           this->active_bat_address_, cell, voltage_mv / 1000.0f, current_ma, temperature_mc / 1000.0f,
           soc_percent, coulomb_mah, voltage_state, temperature_state, balance_state.c_str());
  this->publish_bat_cell_detail_(cell, voltage_mv, current_ma, temperature_mc, soc_percent, coulomb_mah,
                                 voltage_state, temperature_state, balance_state);
  return true;
}

bool PylontechComponent::process_soh_line_(const std::string &line) {
  if (this->active_soh_address_ == 0) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  std::string cleaned = trim(line);
  if (cleaned.empty()) {
    return true;
  }

  if (this->wants_soh_response_(this->active_soh_address_)) {
    this->append_limited_response_(&this->soh_response_buffer_, &this->soh_response_truncated_, cleaned);
  }

  int row_index = 0;
  int voltage_mv = 0;
  int soh_count = 0;
  char soh_status[PYLONTECH_TEXT_SENSOR_MAX_LEN] = {};
  if (std::sscanf(cleaned.c_str(), "%d %d %d %15s", &row_index, &voltage_mv, &soh_count, soh_status) == 4 &&
      row_index >= 0 &&
      row_index < PYLONTECH_MAX_CELLS && voltage_mv > 1000 && voltage_mv < 6000) {
    uint8_t cell = static_cast<uint8_t>(row_index + 1);
    ESP_LOGV(TAG, "Parsed soh cell: battery=%u cell=%u voltage=%.3fV count=%d status=%s",
             this->active_soh_address_, cell, voltage_mv / 1000.0f, soh_count, soh_status);
    this->publish_soh_cell_detail_(cell, voltage_mv, soh_count, soh_status);
  }

  if (cleaned == "Command completed successfully") {
    uint8_t completed_address = this->active_soh_address_;
    this->complete_diagnostic_command_("SOH", completed_address);
    this->publish_soh_response_();
    ESP_LOGV(TAG, "Soh response complete for battery %u", completed_address);
    this->active_soh_address_ = 0;
    if (this->next_soh_address_ != 0) {
      uint8_t next_address = this->next_soh_address_;
      this->next_soh_address_ = this->next_battery_address_(next_address);
      ESP_LOGV(TAG, "SOH sequence next battery: completed=%u next=%u", completed_address, next_address);
      this->defer_until_prompt_([this, next_address]() { this->send_soh_for_address_(next_address); });
    } else {
      this->defer_until_prompt_([this]() {
        this->cancel_timeout("clear_soh_context");
        this->soh_busy_until_ms_ = 0;
        this->clear_soh_context_();
      });
    }
  }
  return true;
}

bool PylontechComponent::process_slave_power_line_(const std::string &line) {
  std::string key;
  std::string value;
  if (!this->extract_key_value_(line, &key, &value)) {
    return false;
  }
  if (key == "Voltage") {
    const float voltage = console_number(value) / 1000.0f;
    if (voltage > 0) {
      for (auto *battery : this->batteries_) {
        if (battery != nullptr && battery->address() == 1)
          battery->mark_seen();
      }
    }
    ESP_LOGV(TAG, "Parsed slave pwr field: voltage=%.3fV", voltage);
    this->publish_slave_number_(&PylontechBattery::publish_voltage, voltage);
    return true;
  }
  if (key == "Current") {
    int current_ma;
    const bool valid = read_console_int(value.c_str(), current_ma);
    this->slave_power_states_.current_ma = valid ? current_ma : 0;
    const float current = valid ? current_ma / 1000.0f : NAN;
    ESP_LOGV(TAG, "Parsed slave pwr field: current=%.3fA", current);
    this->publish_slave_number_(&PylontechBattery::publish_current, current);
    return true;
  }
  if (key == "Temperature") {
    float temperature = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed slave pwr field: temperature=%.1fC", temperature);
    this->publish_slave_number_(&PylontechBattery::publish_temperature, temperature);
    return true;
  }
  if (key == "Coulomb") {
    float soc = console_number(value);
    ESP_LOGV(TAG, "Parsed slave pwr field: coulomb=%.0f%%", soc);
    this->publish_slave_number_(&PylontechBattery::publish_soc, soc);
    return true;
  }
  if (key == "Total Coulomb") {
    float total_coulomb = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed slave pwr field: total_coulomb=%.3fAh", total_coulomb);
    this->publish_slave_number_(&PylontechBattery::publish_total_coulomb, total_coulomb);
    return true;
  }
  if (key == "Max Voltage") {
    float max_voltage = console_number(value) / 1000.0f;
    ESP_LOGV(TAG, "Parsed slave pwr field: max_voltage=%.3fV", max_voltage);
    this->publish_slave_number_(&PylontechBattery::publish_max_voltage, max_voltage);
    return true;
  }
  if (key == "Charge Times") {
    float charge_times = console_number(value);
    ESP_LOGV(TAG, "Parsed slave pwr field: charge_times=%.0f", charge_times);
    this->publish_slave_number_(&PylontechBattery::publish_charge_times, charge_times);
    return true;
  }
  if (key == "Discharge Sec.") {
    float discharge_sec = console_number(value);
    ESP_LOGV(TAG, "Parsed slave pwr field: discharge_sec=%.0fs", discharge_sec);
    this->publish_slave_number_(&PylontechBattery::publish_discharge_sec, discharge_sec);
    return true;
  }
  if (key == "Charge Sec.") {
    float charge_sec = console_number(value);
    ESP_LOGV(TAG, "Parsed slave pwr field: charge_sec=%.0fs", charge_sec);
    this->publish_slave_number_(&PylontechBattery::publish_charge_sec, charge_sec);
    return true;
  }
  if (key == "Basic Status") {
    this->slave_power_states_.base_state = value;
    ESP_LOGV(TAG, "Parsed slave pwr field: basic_status=%s", value.c_str());
    this->publish_system_status_from_power_state_(value);
    this->publish_slave_text_(&PylontechBattery::publish_base_state, value);
    return true;
  }
  if (key == "Volt Status") {
    this->slave_power_states_.voltage_state = value;
    ESP_LOGV(TAG, "Parsed slave pwr field: voltage_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_voltage_state, value);
    return true;
  }
  if (key == "Current Status") {
    this->slave_power_states_.current_state = value;
    ESP_LOGV(TAG, "Parsed slave pwr field: current_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_current_state, value);
    return true;
  }
  if (key == "Tmpr. Status" || key == "Temp Status" || key == "Temperature Status") {
    this->slave_power_states_.temperature_state = value;
    ESP_LOGV(TAG, "Parsed slave pwr field: temperature_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_temperature_state, value);
    return true;
  }
  if (key == "Coul. Status" || key == "Coulomb Status") {
    ESP_LOGV(TAG, "Parsed slave pwr field: coulomb_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_coulomb_state, value);
    return true;
  }
  if (key == "Soh. Status" || key == "SOH Status") {
    ESP_LOGV(TAG, "Parsed slave pwr field: soh_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_soh_state, value);
    return true;
  }
  if (key == "Heater Status") {
    ESP_LOGV(TAG, "Parsed slave pwr field: heater_status=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_heater_state, value);
    return true;
  }
  if (key == "Protect ENA") {
    ESP_LOGV(TAG, "Parsed slave pwr field: protect_ena=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_protect_ena, value);
    return true;
  }
  if (key == "Bat Events") {
    ESP_LOGV(TAG, "Parsed slave pwr field: bat_events=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_bat_events, value);
    return true;
  }
  if (key == "Power Events") {
    ESP_LOGV(TAG, "Parsed slave pwr field: power_events=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_power_events, value);
    return true;
  }
  if (key == "System Fault") {
    this->slave_power_states_.system_alarm_state = value;
    ESP_LOGV(TAG, "Parsed slave pwr field: system_fault=%s", value.c_str());
    this->publish_slave_text_(&PylontechBattery::publish_system_fault, value);
    return true;
  }

  return false;
}

bool PylontechComponent::extract_key_value_(const std::string &line, std::string *key, std::string *value) const {
  std::string normalized = line;
  size_t end = normalized.find_first_of("\r\n");
  if (end != std::string::npos) {
    normalized = normalized.substr(0, end);
  }

  size_t separator = normalized.find(':');
  if (separator == std::string::npos) {
    return false;
  }

  auto trim = [](const std::string &text) {
    const char *whitespace = " \t\r\n";
    size_t first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
      return std::string();
    }
    size_t last = text.find_last_not_of(whitespace);
    return text.substr(first, last - first + 1);
  };

  *key = trim(normalized.substr(0, separator));
  *value = trim(normalized.substr(separator + 1));
  return !key->empty();
}

int PylontechComponent::extract_int_(const std::string &value) const {
  const char *cursor = value.c_str();
  while (*cursor != '\0' && ((*cursor < '0' || *cursor > '9') && *cursor != '-')) {
    cursor++;
  }
  return std::atoi(cursor);
}

void PylontechComponent::publish_slave_number_(void (PylontechBattery::*publisher)(float) const, float value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == 1) {
      (battery->*publisher)(value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed slave field, but no sensor block is declared with battery: 1");
  }
}

void PylontechComponent::publish_slave_text_(void (PylontechBattery::*publisher)(const std::string &) const,
                                             const std::string &value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == 1) {
      (battery->*publisher)(value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed slave field, but no text_sensor block is declared with battery: 1");
  }
}

void PylontechComponent::publish_info_number_(void (PylontechBattery::*publisher)(float) const, float value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_info_address_) {
      (battery->*publisher)(value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed info field, but no sensor block is declared with battery: %u", this->active_info_address_);
  }
}

void PylontechComponent::publish_info_text_(void (PylontechBattery::*publisher)(const std::string &) const,
                                            const std::string &value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_info_address_) {
      (battery->*publisher)(value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed info field, but no text_sensor block is declared with battery: %u",
             this->active_info_address_);
  }
}

void PylontechComponent::publish_stat_number_(void (PylontechBattery::*publisher)(float) const, float value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_stat_address_) {
      (battery->*publisher)(value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed stat field, but no sensor block is declared with battery: %u", this->active_stat_address_);
  }
}

void PylontechComponent::publish_stat_field_(uint8_t field, float value) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_stat_address_) {
      battery->publish_stat_field(field, value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed stat field, but no sensor block is declared with battery: %u", this->active_stat_address_);
  }
}

void PylontechComponent::publish_getpwr_summary_(float voltage_mv, float current_ma, float temperature_mc, float residual_ma,
                                                 const std::string &base_state,
                                                 const std::string &voltage_state,
                                                 const std::string &current_state,
                                                 const std::string &temperature_state) {
  this->publish_system_status_from_power_state_(base_state);
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_getpwr_address_) {
      battery->publish_getpwr_values(voltage_mv, current_ma, temperature_mc, residual_ma, base_state, voltage_state,
                                      current_state, temperature_state);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed getpwr summary, but no sensor block is declared with battery: %u",
             this->active_getpwr_address_);
  }
}

void PylontechComponent::publish_getpwr_tail_(int tail_1_value, int tail_2_value) {
  this->active_getpwr_tail_published_ = true;
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_getpwr_address_) {
      battery->publish_getpwr_tail(tail_1_value, tail_2_value);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed getpwr tail, but no sensor block is declared with battery: %u",
             this->active_getpwr_address_);
  }
}

void PylontechComponent::publish_getpwr_cell_voltage_delta_(float value) {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_getpwr_address_) {
      battery->publish_getpwr_cell_voltage_delta(value);
    }
  }
}

void PylontechComponent::publish_bat_cell_current_delta_(float value) {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_bat_address_) {
      battery->publish_bat_cell_current_delta(value);
    }
  }
}

void PylontechComponent::publish_getpwr_cell_detail_(uint8_t cell, int voltage_mv, int temperature_mc,
                                                    bool has_temperature, const std::string &voltage_state,
                                                    const std::string &temperature_state) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_getpwr_address_) {
      if (has_temperature)
        battery->publish_cell_detail(cell, voltage_mv, temperature_mc, voltage_state, temperature_state);
      else
        battery->publish_cell_voltage(cell, voltage_mv);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed getpwr cell, but no sensor block is declared with battery: %u",
             this->active_getpwr_address_);
  }
}

void PylontechComponent::publish_bat_cell_detail_(uint8_t cell, int voltage_mv, int current_ma, int temperature_mc,
                                                  int soc_percent, int coulomb_mah,
                                                  const std::string &voltage_state,
                                                  const std::string &temperature_state,
                                                  const std::string &balance_state) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_bat_address_) {
      battery->publish_bat_cell_detail(cell, voltage_mv, current_ma, temperature_mc, soc_percent, coulomb_mah,
                                       voltage_state, temperature_state, balance_state);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed bat cell, but no sensor block is declared with battery: %u", this->active_bat_address_);
  }
}

void PylontechComponent::publish_soh_cell_detail_(uint8_t cell, int voltage_mv, int soh_count,
                                                  const std::string &soh_status) {
  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_soh_address_) {
      battery->publish_soh_cell_detail(cell, voltage_mv, soh_count, soh_status);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed soh cell, but no sensor block is declared with battery: %u", this->active_soh_address_);
  }
}

bool PylontechComponent::append_limited_response_(PylontechBuffer *buffer, bool *truncated, const std::string &line) {
  if (buffer == nullptr || truncated == nullptr || line.empty()) {
    return false;
  }
  const size_t separator_len = buffer->empty() ? 0 : 3;
  if (buffer->length() + separator_len + line.length() >= PYLONTECH_MAX_INFO_RESPONSE_LENGTH) {
    *truncated = true;
    return false;
  }
  if (!buffer->empty()) {
    *buffer += " | ";
  }
  buffer->append(line.data(), line.size());
  return true;
}

bool PylontechComponent::wants_info_response_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address && battery->has_info_response_text_sensor())
      return true;
  }
  return false;
}

bool PylontechComponent::wants_getpwr_response_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address && battery->has_getpwr_response_text_sensor())
      return true;
  }
  return false;
}

bool PylontechComponent::wants_stat_response_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address && battery->has_stat_response_text_sensor())
      return true;
  }
  return false;
}

bool PylontechComponent::wants_bat_response_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address && battery->has_bat_response_text_sensor())
      return true;
  }
  return false;
}

bool PylontechComponent::wants_soh_response_(uint8_t address) const {
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == address && battery->has_soh_response_text_sensor())
      return true;
  }
  return false;
}

void PylontechComponent::publish_info_response_() {
  if (!this->wants_info_response_(this->active_info_address_)) {
    return;
  }
  std::string response;
  bool separator_pending = false;
  for (char c : this->info_full_response_buffer_) {
    if (c == '\r' || c == '\n') {
      if (!response.empty()) {
        separator_pending = true;
      }
      continue;
    }
    if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E) {
      continue;
    }
    if (separator_pending) {
      response += " | ";
      separator_pending = false;
    }
    response += c;
  }
  if (this->info_response_truncated_) {
    response += " | [truncated]";
  }

  this->log_response_chunks_("INFO complete response", this->active_info_address_, response);

  std::string text_sensor_response = response;
  if (text_sensor_response.length() > PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH) {
    text_sensor_response.resize(PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH);
    text_sensor_response += " [truncated]";
  }
  this->publish_info_text_(&PylontechBattery::publish_info_response, text_sensor_response);
}

void PylontechComponent::publish_getpwr_response_() {
  if (!this->wants_getpwr_response_(this->active_getpwr_address_)) {
    return;
  }
  std::string response(this->getpwr_response_buffer_.data(), this->getpwr_response_buffer_.size());
  if (this->getpwr_response_truncated_) {
    response += " | [truncated]";
  }

  this->log_response_chunks_("GETPWR complete response", this->active_getpwr_address_, response);

  std::string text_sensor_response = response;
  if (text_sensor_response.length() > PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH) {
    text_sensor_response.resize(PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH);
    text_sensor_response += " [truncated]";
  }

  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_getpwr_address_) {
      battery->publish_getpwr_response(text_sensor_response);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed getpwr response, but no text_sensor block is declared with battery: %u",
             this->active_getpwr_address_);
  }
}

void PylontechComponent::publish_stat_response_() {
  if (!this->wants_stat_response_(this->active_stat_address_)) {
    return;
  }
  std::string response(this->stat_response_buffer_.data(), this->stat_response_buffer_.size());
  if (this->stat_response_truncated_) {
    response += " | [truncated]";
  }

  this->log_response_chunks_("STAT complete response", this->active_stat_address_, response);

  std::string text_sensor_response = response;
  if (text_sensor_response.length() > PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH) {
    text_sensor_response.resize(PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH);
    text_sensor_response += " [truncated]";
  }

  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_stat_address_) {
      battery->publish_stat_response(text_sensor_response);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed stat response, but no text_sensor block is declared with battery: %u",
             this->active_stat_address_);
  }
}

void PylontechComponent::publish_bat_response_() {
  if (!this->wants_bat_response_(this->active_bat_address_)) {
    return;
  }
  std::string response(this->bat_response_buffer_.data(), this->bat_response_buffer_.size());
  if (this->bat_response_truncated_) {
    response += " | [truncated]";
  }

  this->log_response_chunks_("BAT complete response", this->active_bat_address_, response);

  std::string text_sensor_response = response;
  if (text_sensor_response.length() > PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH) {
    text_sensor_response.resize(PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH);
    text_sensor_response += " [truncated]";
  }

  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_bat_address_) {
      battery->publish_bat_response(text_sensor_response);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed bat response, but no text_sensor block is declared with battery: %u",
             this->active_bat_address_);
  }
}

void PylontechComponent::publish_soh_response_() {
  if (!this->wants_soh_response_(this->active_soh_address_)) {
    return;
  }
  std::string response(this->soh_response_buffer_.data(), this->soh_response_buffer_.size());
  if (this->soh_response_truncated_) {
    response += " | [truncated]";
  }

  this->log_response_chunks_("SOH complete response", this->active_soh_address_, response);

  std::string text_sensor_response = response;
  if (text_sensor_response.length() > PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH) {
    text_sensor_response.resize(PYLONTECH_TEXT_SENSOR_RESPONSE_LENGTH);
    text_sensor_response += " [truncated]";
  }

  bool published = false;
  for (auto *battery : this->batteries_) {
    if (battery != nullptr && battery->address() == this->active_soh_address_) {
      battery->publish_soh_response(text_sensor_response);
      published = true;
    }
  }
  if (!published) {
    ESP_LOGV(TAG, "Parsed soh response, but no text_sensor block is declared with battery: %u",
             this->active_soh_address_);
  }
}

void PylontechComponent::publish_getpwr_tail_from_response_() {
  if (this->active_getpwr_tail_published_) {
    return;
  }

  int previous_single_numeric = 0;
  int last_single_numeric = 0;
  uint8_t single_numeric_count = 0;
  std::string segment;
  segment.reserve(96);
  auto local_trim = [](const std::string &text) {
    size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin]))) {
      begin++;
    }
    size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
      end--;
    }
    return text.substr(begin, end - begin);
  };
  auto handle_segment = [this, &previous_single_numeric, &last_single_numeric, &single_numeric_count,
                         &local_trim](const std::string &raw_segment) {
    std::string cleaned = local_trim(raw_segment);
    if (cleaned.empty() || cleaned == "Command completed successfully") {
      return;
    }

    std::string token;
    token.reserve(24);
    uint8_t token_count = 0;
    int only_value = 0;
    bool has_separator = false;
    for (char c : cleaned) {
      if (c == '#') {
        has_separator = true;
        std::string value = local_trim(token);
        if (!value.empty()) {
          token_count++;
          only_value = this->extract_int_(value);
        }
        token.clear();
      } else {
        token += c;
      }
    }
    if (!has_separator) {
      return;
    }

    std::string value = local_trim(token);
    if (!value.empty()) {
      token_count++;
      only_value = this->extract_int_(value);
    }
    if (token_count == 1) {
      previous_single_numeric = last_single_numeric;
      last_single_numeric = only_value;
      if (single_numeric_count < 2) {
        single_numeric_count++;
      }
    }
  };

  for (char c : this->getpwr_response_buffer_) {
    if (c == '|') {
      handle_segment(segment);
      segment.clear();
    } else {
      segment += c;
    }
  }
  handle_segment(segment);

  if (single_numeric_count < 2) {
    ESP_LOGV(TAG, "GETPWR tail not found for battery %u: single_numeric_fields=%u", this->active_getpwr_address_,
             static_cast<unsigned>(single_numeric_count));
    return;
  }

  int tail_1_value = previous_single_numeric;
  int tail_2_value = last_single_numeric;
  ESP_LOGV(TAG, "GETPWR parsed tail from complete response: battery=%u tail_1=%d tail_2=%d",
           this->active_getpwr_address_, tail_1_value, tail_2_value);
  this->publish_getpwr_tail_(tail_1_value, tail_2_value);
}

void PylontechComponent::clear_getpwr_context_() {
  const bool timed_out = this->active_getpwr_address_ != 0;
  ESP_LOGV(TAG, "Getpwr sequence complete");
  this->timeout_diagnostic_command_();
  if (timed_out)
    this->start_timeout_cooldown_();
  this->getpwr_busy_until_ms_ = 0;
  this->active_getpwr_address_ = 0;
  this->next_getpwr_address_ = 0;
  this->active_getpwr_cell_ = 0;
  this->active_getpwr_tail_published_ = false;
  this->active_getpwr_tail_pending_ = false;
  this->active_getpwr_tail_1_value_ = 0;
  this->active_getpwr_summary_field_count_ = 0;
  this->active_getpwr_cell_field_ = 0;
  this->active_getpwr_cell_voltage_mv_ = 0;
  this->active_getpwr_cell_temperature_mc_ = 0;
  this->active_getpwr_cell_voltage_state_.clear();
  this->active_getpwr_cell_temperature_state_.clear();
  this->getpwr_response_buffer_.clear();
  this->getpwr_response_truncated_ = false;
  this->process_pending_requests_();
}

void PylontechComponent::clear_stat_context_() {
  const bool timed_out = this->active_stat_address_ != 0;
  ESP_LOGV(TAG, "Stat sequence complete");
  this->timeout_diagnostic_command_();
  if (timed_out)
    this->start_timeout_cooldown_();
  this->stat_busy_until_ms_ = 0;
  this->active_stat_address_ = 0;
  this->next_stat_address_ = 0;
  this->stat_response_buffer_.clear();
  this->stat_response_truncated_ = false;
  if (timed_out && this->pending_bat_after_stat_) {
    this->pending_bat_request_ = true;
  } else if (this->pending_bat_after_stat_ && !this->command_busy_()) {
    this->pending_bat_after_stat_ = false;
    if (this->start_bat_sequence_())
      return;
  }
  if (timed_out && this->pending_soh_after_stat_) {
    this->pending_soh_request_ = true;
  } else if (this->pending_soh_after_stat_ && !this->command_busy_()) {
    this->pending_soh_after_stat_ = false;
    if (this->start_soh_sequence_())
      return;
  }
  this->pending_bat_after_stat_ = false;
  this->pending_soh_after_stat_ = false;
  if (this->active_slow_sequence_) {
    this->active_slow_sequence_ = false;
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->process_pending_requests_();
}

void PylontechComponent::clear_bat_context_() {
  const bool timed_out = this->active_bat_address_ != 0;
  ESP_LOGV(TAG, "Bat sequence complete");
  this->timeout_diagnostic_command_();
  if (timed_out)
    this->start_timeout_cooldown_();
  this->bat_busy_until_ms_ = 0;
  this->active_bat_address_ = 0;
  this->next_bat_address_ = 0;
  this->bat_response_buffer_.clear();
  this->bat_response_truncated_ = false;
  if (timed_out && this->pending_soh_after_bat_) {
    this->pending_soh_request_ = true;
  } else if (this->pending_soh_after_bat_ && !this->command_busy_()) {
    this->pending_soh_after_bat_ = false;
    if (this->start_soh_sequence_())
      return;
  }
  this->pending_soh_after_bat_ = false;
  if (this->active_slow_sequence_) {
    this->active_slow_sequence_ = false;
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->process_pending_requests_();
}

void PylontechComponent::clear_soh_context_() {
  const bool timed_out = this->active_soh_address_ != 0;
  ESP_LOGV(TAG, "Soh sequence complete");
  this->timeout_diagnostic_command_();
  if (timed_out)
    this->start_timeout_cooldown_();
  this->soh_busy_until_ms_ = 0;
  this->active_soh_address_ = 0;
  this->next_soh_address_ = 0;
  this->soh_response_buffer_.clear();
  this->soh_response_truncated_ = false;
  if (this->active_slow_sequence_) {
    this->active_slow_sequence_ = false;
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->process_pending_requests_();
}

void PylontechComponent::process_pending_requests_() {
  this->process_pending_console_request_();
  if (this->command_busy_()) {
    return;
  }
  this->process_pending_info_request_();
  if (!this->pending_info_request_) {
    this->process_pending_stat_request_();
  }
  if (!this->pending_info_request_ && !this->pending_stat_request_) {
    this->process_pending_bat_request_();
  }
  if (!this->pending_info_request_ && !this->pending_stat_request_ && !this->pending_bat_request_) {
    this->process_pending_soh_request_();
  }
  if (!this->pending_info_request_ && !this->pending_stat_request_ && !this->pending_bat_request_ &&
      !this->pending_soh_request_) {
    this->process_pending_slow_request_();
  }
}

void PylontechComponent::process_pending_console_request_() {
  if (this->command_busy_()) {
    return;
  }
  if (this->pending_us2000b_initialization_) {
    this->pending_us2000b_initialization_ = false;
    this->start_us2000b_initialization_();
  } else if (this->pending_login_debug_) {
    this->pending_login_debug_ = false;
    this->start_login_debug_();
  }
}

void PylontechComponent::process_pending_info_request_() {
  if (!this->pending_info_request_ || this->command_busy_()) {
    return;
  }
  ESP_LOGV(TAG, "Starting queued info request");
  this->pending_info_request_ = false;
  if (this->enable_info_) {
    this->schedule_next_automatic_info_(this->info_interval_);
  }
  this->start_info_sequence_();
}

void PylontechComponent::process_pending_stat_request_() {
  if (!this->pending_stat_request_ || this->command_busy_()) {
    return;
  }
  ESP_LOGV(TAG, "Starting queued stat request");
  this->pending_stat_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->start_stat_sequence_();
}

void PylontechComponent::process_pending_bat_request_() {
  if (!this->pending_bat_request_ || this->command_busy_()) {
    return;
  }
  ESP_LOGV(TAG, "Starting queued bat request");
  this->pending_bat_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->start_bat_sequence_();
}

void PylontechComponent::process_pending_soh_request_() {
  if (!this->pending_soh_request_ || this->command_busy_()) {
    return;
  }
  ESP_LOGV(TAG, "Starting queued soh request");
  this->pending_soh_request_ = false;
  if (this->enable_stat_ || this->enable_bat_ || this->enable_soh_) {
    this->schedule_next_automatic_slow_(this->slow_interval_);
  }
  this->start_soh_sequence_();
}

void PylontechComponent::process_pending_slow_request_() {
  if (!this->pending_slow_request_ || this->command_busy_()) {
    return;
  }
  ESP_LOGV(TAG, "Starting queued slow loop request");
  this->pending_slow_request_ = false;
  this->start_slow_sequence_();
}

bool PylontechComponent::command_busy_() const {
  const uint32_t now = millis();
  return deadline_pending(now, this->info_busy_until_ms_) || deadline_pending(now, this->getpwr_busy_until_ms_) ||
         deadline_pending(now, this->stat_busy_until_ms_) || deadline_pending(now, this->bat_busy_until_ms_) ||
         deadline_pending(now, this->soh_busy_until_ms_) || deadline_pending(now, this->command_cooldown_until_ms_) ||
         !this->response_capture_command_.empty() || this->waiting_for_prompt_ ||
         this->pending_tx_command_active_ ||
         this->pending_pwr_after_pwrsys_ || this->pending_getpwr_after_pwr_ || this->login_debug_active_ ||
         this->us2000b_initialization_active_;
}

void PylontechComponent::log_response_chunks_(const char *prefix, uint8_t address,
                                              const std::string &response) const {
  if (response.empty()) {
    ESP_LOGV(TAG, "%s battery %u: <empty>", prefix, address);
    return;
  }

  uint16_t chunk = 1;
  for (size_t pos = 0; pos < response.length(); pos += PYLONTECH_RESPONSE_LOG_CHUNK_LENGTH) {
    std::string part = response.substr(pos, PYLONTECH_RESPONSE_LOG_CHUNK_LENGTH);
    if (address == 0) {
      ESP_LOGV(TAG, "%s [%u]: %s", prefix, chunk, part.c_str());
    } else {
      ESP_LOGV(TAG, "%s battery %u [%u]: %s", prefix, address, chunk, part.c_str());
    }
    chunk++;
  }
}

void PylontechComponent::start_response_capture_(const char *command) {
  this->cancel_timeout("response_capture_timeout");
  this->response_capture_command_ = command;
  if (std::strcmp(command, "pwr") == 0) {
    this->slave_power_states_ = {};
    this->reset_pwr_aggregates_();
    for (auto *battery : this->batteries_) {
      if (battery != nullptr)
        battery->begin_presence_cycle();
    }
  }
  this->begin_diagnostic_command_(std::strcmp(command, "pwrsys") == 0 ? "PWRSYS" : "PWR", 0);
}

void PylontechComponent::clear_response_capture_(const char *reason) {
  if (this->response_capture_command_.empty()) {
    return;
  }
  bool timed_out = std::strcmp(reason, "timeout") == 0;
  bool fast_command = this->response_capture_command_ == "pwrsys" || this->response_capture_command_ == "pwr";
  const bool timed_out_pwrsys = timed_out && this->response_capture_command_ == "pwrsys" &&
                                this->pending_pwr_after_pwrsys_;
  const bool pwr_command = this->response_capture_command_ == "pwr";
  this->cancel_timeout("response_capture_timeout");
  if (timed_out) {
    this->timeout_diagnostic_command_();
    this->start_timeout_cooldown_();
  } else {
    this->fail_diagnostic_command_(reason);
  }
  ESP_LOGW(TAG, "%s %s", this->response_capture_command_.c_str(), reason);
  if (timed_out && fast_command) {
    this->fast_command_failures_++;
    bool cooldown_elapsed = !this->login_debug_recovery_has_run_ ||
                            static_cast<uint32_t>(millis() - this->last_login_debug_recovery_ms_) >=
                                this->login_debug_recovery_interval_;
    if (this->enable_login_debug_recovery_ &&
        this->fast_command_failures_ >= this->login_debug_failure_threshold_ && cooldown_elapsed) {
      ESP_LOGW(TAG, "Fast communication failed %u times; queuing login debug recovery",
               this->fast_command_failures_);
      this->pending_login_debug_ = true;
    }
  }
  if (pwr_command) {
    this->finish_pwr_presence_(false);
  }
  this->response_capture_command_.clear();
  this->expected_command_echo_.clear();
  this->received_command_echo_.clear();
  this->pending_pwr_after_pwrsys_ = false;
  if (timed_out_pwrsys) {
    this->schedule_pwr_probe_after_pwrsys_failure_("timeout");
    return;
  }
  this->pending_getpwr_after_pwr_ = false;
  this->process_pending_requests_();
}

void PylontechComponent::finish_pwr_presence_(bool completed) {
  bool recovered = false;
  for (auto *battery : this->batteries_) {
    if (battery == nullptr)
      continue;
    recovered |= battery->finish_presence_cycle(completed);
    if (completed && !battery->is_missing() && battery->address() == 1 &&
        this->has_observed_role_ && this->observed_role_ == PYLONTECH_ROLE_SLAVE)
      battery->publish_operating_permissions(this->slave_power_states_);
  }
  if (recovered) {
    this->pending_info_request_ |= this->enable_info_;
    this->pending_slow_request_ |= this->enable_stat_ || this->enable_bat_ || this->enable_soh_;
  }
}

void PylontechComponent::schedule_pwrsys_login_debug_recovery_(const char *reason) {
  this->cancel_timeout("response_capture_timeout");
  this->cancel_timeout("send_pwr_after_pwrsys_timeout");
  this->cancel_timeout("login_debug_after_pwrsys_reject");
  this->response_capture_command_.clear();
  this->expected_command_echo_.clear();
  this->received_command_echo_.clear();
  this->pending_pwr_after_pwrsys_ = false;
  this->pending_getpwr_after_pwr_ = false;

  const bool cooldown_elapsed = !this->login_debug_recovery_has_run_ ||
                                static_cast<uint32_t>(millis() - this->last_login_debug_recovery_ms_) >=
                                    this->login_debug_recovery_interval_;
  if (!this->enable_login_debug_recovery_ || !cooldown_elapsed) {
    ESP_LOGW(TAG, "PWRSYS %s needs login debug recovery, but automatic recovery is disabled or cooling down", reason);
    this->schedule_pwr_probe_after_pwrsys_failure_(reason);
    return;
  }

  this->pending_pwrsys_retry_after_login_debug_ = true;
  this->pending_login_debug_ = true;
  this->set_timeout("login_debug_after_pwrsys_reject", this->command_gap_ms_, [this]() {
    if (this->command_busy_()) {
      this->process_pending_requests_();
      return;
    }
    this->pending_login_debug_ = false;
    this->start_login_debug_();
  });
}

void PylontechComponent::schedule_pwr_probe_after_pwrsys_failure_(const char *reason) {
  this->cancel_timeout("response_capture_timeout");
  this->cancel_timeout("send_pwr_after_pwrsys_timeout");
  this->response_capture_command_.clear();
  this->expected_command_echo_.clear();
  this->received_command_echo_.clear();
  this->pending_pwr_after_pwrsys_ = false;
  this->pending_getpwr_after_pwr_ = this->enable_getpwr_;

  this->set_timeout("send_pwr_after_pwrsys_timeout", this->command_gap_ms_, [this, reason]() {
    if (!this->response_capture_command_.empty() || this->login_debug_active_ ||
        this->us2000b_initialization_active_) {
      ESP_LOGV(TAG, "PWRSYS %s probe delayed because the console is busy", reason);
      this->schedule_pwr_probe_after_pwrsys_failure_(reason);
      return;
    }
    ESP_LOGV(TAG, "PWRSYS %s; probing PWR to classify role", reason);
    this->start_response_capture_("pwr");
    this->write_console_command_("pwr");
  });
}

void PylontechComponent::append_response_capture_line_(const std::string &line) {
  if (this->response_capture_command_.empty()) {
    return;
  }

  if (line == "Command completed successfully") {
    const bool completed_pwrsys = this->response_capture_command_ == "pwrsys";
    const bool completed_pwr = this->response_capture_command_ == "pwr";
    if (completed_pwrsys)
      this->update_system_derived_();
    this->complete_diagnostic_command_(completed_pwrsys ? "PWRSYS" : "PWR", 0);
    if (completed_pwr) {
      this->publish_pwr_aggregates_();
      this->fast_command_failures_ = 0;
      this->on_fast_command_success_();
      this->finish_pwr_presence_(true);
    }
    this->cancel_timeout("response_capture_timeout");
    this->response_capture_command_.clear();
    if (completed_pwrsys && this->pending_pwr_after_pwrsys_) {
      this->pending_pwr_after_pwrsys_ = false;
      this->defer_until_prompt_([this]() {
        ESP_LOGV(TAG, "TX: pwr");
        this->start_response_capture_("pwr");
        this->write_console_command_("pwr");
      });
    } else if (completed_pwr && this->pending_getpwr_after_pwr_) {
      this->pending_getpwr_after_pwr_ = false;
      this->defer_until_prompt_([this]() {
        if (!this->command_busy_()) {
          if (!this->start_getpwr_sequence_())
            this->process_pending_requests_();
        }
      });
    } else {
      this->defer_until_prompt_([this]() { this->process_pending_requests_(); });
    }
  }
}

void PylontechForceSlaveSwitch::setup() {
  if (this->parent_ != nullptr) {
    this->publish_state(this->parent_->is_slave_mode());
  }
}

void PylontechForceSlaveSwitch::dump_config() {
  LOG_SWITCH("", "Pylontech Force Slave Mode", this);
}

void PylontechForceSlaveSwitch::write_state(bool state) {
  if (this->parent_ != nullptr) {
    this->parent_->set_force_slave_mode(state);
  }
  this->publish_state(state);
}

void PylontechInfoButton::dump_config() {
  LOG_BUTTON("", "Pylontech Request Info", this);
}

void PylontechInfoButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_info_update();
  }
}

void PylontechGetPowerButton::dump_config() {
  LOG_BUTTON("", "Pylontech Request Getpwr", this);
}

void PylontechGetPowerButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_getpwr_update();
  }
}

void PylontechStatButton::dump_config() {
  LOG_BUTTON("", "Pylontech Request Stat", this);
}

void PylontechStatButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_stat_update();
  }
}

void PylontechBatButton::dump_config() {
  LOG_BUTTON("", "Pylontech Request Bat", this);
}

void PylontechBatButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_bat_update();
  }
}

void PylontechSohButton::dump_config() {
  LOG_BUTTON("", "Pylontech Request Soh", this);
}

void PylontechSohButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_soh_update();
  }
}

void PylontechLoginDebugButton::dump_config() {
  LOG_BUTTON("", "Pylontech Login Debug", this);
}

void PylontechLoginDebugButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_login_debug();
  }
}

void PylontechUS2000BInitializationButton::dump_config() {
  LOG_BUTTON("", "Pylontech US2000B Initialization", this);
}

void PylontechUS2000BInitializationButton::press_action() {
  if (this->parent_ != nullptr) {
    this->parent_->request_us2000b_initialization();
  }
}

}  // namespace pylontech
}  // namespace esphome





