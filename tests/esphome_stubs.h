#pragma once

#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

#define ESP_LOGVV(...) ((void) 0)
#define ESP_LOGV(...) ((void) 0)
#define ESP_LOGD(...) ((void) 0)
#define ESP_LOGI(...) ((void) 0)
#define ESP_LOGW(...) ((void) 0)
#define ESP_LOGE(...) ((void) 0)
#define ESP_LOGCONFIG(...) ((void) 0)
#define LOG_SENSOR(...) ((void) 0)
#define LOG_BINARY_SENSOR(...) ((void) 0)
#define LOG_TEXT_SENSOR(...) ((void) 0)
#define LOG_SWITCH(...) ((void) 0)
#define LOG_BUTTON(...) ((void) 0)
#define LOG_UPDATE_INTERVAL(...) ((void) 0)

namespace esphome {
inline uint32_t replay_clock = 100;
inline uint32_t millis() { return replay_clock; }
namespace setup_priority {
constexpr float DATA = 0;
}

template<typename T> struct RAMAllocator : std::allocator<T> {
  enum { ALLOC_INTERNAL = 1, ALLOC_EXTERNAL = 2 };
  template<typename U> struct rebind {
    using other = RAMAllocator<U>;
  };
  explicit RAMAllocator(int = 0) {}
  template<typename U> RAMAllocator(const RAMAllocator<U> &) {}
};

class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  virtual float get_setup_priority() const { return 0; }
  void set_timeout(const char *name, uint32_t, std::function<void()> callback) {
    timeouts_[name] = std::move(callback);
  }
  void cancel_timeout(const char *name) { timeouts_.erase(name); }
  void set_interval(const char *, uint32_t, std::function<void()>) {}
  void mark_failed() {}
  bool fire_timeout(const char *name) {
    const auto current = timeouts_.find(name);
    if (current == timeouts_.end())
      return false;
    auto callback = std::move(current->second);
    timeouts_.erase(current);
    callback();
    return true;
  }

 private:
  std::map<std::string, std::function<void()>> timeouts_;
};

class PollingComponent : public Component {
 public:
  virtual void update() = 0;
};

template<typename T> class Entity {
 public:
  T state{};
  unsigned publications{0};
  bool has_state() const { return valid_; }
  void publish_state(T value) {
    this->state = std::move(value);
    this->valid_ = true;
    ++this->publications;
  }
  void invalidate_state() { this->valid_ = false; }

 private:
  bool valid_{false};
};

namespace sensor {
class Sensor : public Entity<float> {
 public:
  Sensor() { this->state = NAN; }
};
}
namespace binary_sensor {
using BinarySensor = Entity<bool>;
}
namespace text_sensor {
using TextSensor = Entity<std::string>;
}
namespace uart {
constexpr int UART_CONFIG_PARITY_NONE = 0;
class UARTDevice {
 protected:
  void write_str(const char *) {}
  void write_array(const uint8_t *, size_t) {}
  size_t available() const { return 0; }
  bool read_byte(uint8_t *) { return false; }
  int read() { return -1; }
  void check_uart_settings(int, int, int, int) {}
};
}
namespace button {
class Button {
 public:
  virtual ~Button() = default;
  virtual void press_action() = 0;
};
}
namespace switch_ {
class Switch : public Entity<bool> {
 public:
  virtual ~Switch() = default;
  virtual void write_state(bool) = 0;
};
}
}  // namespace esphome
