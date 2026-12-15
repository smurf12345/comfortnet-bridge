#pragma once
// Home Assistant climate entity for the thermostat, built on the bus node.
//
// State comes from what the thermostat reports: its status reply (mode, setpoints,
// hold, room temperature and humidity; needs "Bus node: poll thermostat status") and
// the demands it sends the furnace (action; heard on the bus without polling).
// Changes from Home Assistant go out as the thermostat setting commands the node
// already sends (CmdRef 01/02/05/06/08), so they need "Thermostat: allow setting
// writes" ON and a joined node, and each one is checked against the next status. The
// entity never shows a requested value: it changes when the thermostat confirms it.
//
// Reports in degrees F (the thermostat's bus unit); Home Assistant converts for
// users who display Celsius. Needs ESPHome 2026.11 or later (climate feature flags,
// fixed temperature unit).

#include <cstring>

#include "esphome/components/climate/climate.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#include "climate_map.h"
#include "comfortnet_diag.h"

namespace esphome {
namespace comfortnet_diag {

class BridgeClimate : public climate::Climate, public Component {
 public:
  static constexpr const char *PRESET_SCHEDULE = "Schedule";
  static constexpr const char *PRESET_HOLD = "Hold";

  void setup() override { this->publish_state(); }

  void loop() override {
    const uint32_t now = millis();
    if (now - this->last_check_ms_ < 500) return;
    this->last_check_ms_ = now;
    if (this->update_from_bus_()) this->publish_state();
  }

  float get_setup_priority() const override { return setup_priority::DATA; }

 protected:
  using Map = ctd::climate_map::Mode;
  using MapAction = ctd::climate_map::Action;
  using MapPreset = ctd::climate_map::Preset;

  static climate::ClimateMode to_climate_(Map m) {
    switch (m) {
      case Map::COOL: return climate::CLIMATE_MODE_COOL;
      case Map::HEAT: return climate::CLIMATE_MODE_HEAT;
      case Map::HEAT_COOL: return climate::CLIMATE_MODE_HEAT_COOL;
      default: return climate::CLIMATE_MODE_OFF;
    }
  }
  static Map from_climate_(climate::ClimateMode m) {
    switch (m) {
      case climate::CLIMATE_MODE_OFF: return Map::OFF;
      case climate::CLIMATE_MODE_COOL: return Map::COOL;
      case climate::CLIMATE_MODE_HEAT: return Map::HEAT;
      case climate::CLIMATE_MODE_HEAT_COOL: return Map::HEAT_COOL;
      default: return Map::UNKNOWN;
    }
  }

  climate::ClimateTraits traits() override {
    climate::ClimateTraits t;
    t.add_feature_flags(climate::CLIMATE_SUPPORTS_CURRENT_TEMPERATURE |
                        climate::CLIMATE_SUPPORTS_TWO_POINT_TARGET_TEMPERATURE |
                        climate::CLIMATE_SUPPORTS_CURRENT_HUMIDITY | climate::CLIMATE_SUPPORTS_ACTION);
    t.set_supported_modes({climate::CLIMATE_MODE_OFF, climate::CLIMATE_MODE_HEAT, climate::CLIMATE_MODE_COOL,
                           climate::CLIMATE_MODE_HEAT_COOL});
    t.set_temperature_unit(TemperatureUnit::FAHRENHEIT);
    t.set_visual_min_temperature(ctd::HEAT_MIN_F < ctd::COOL_MIN_F ? ctd::HEAT_MIN_F : ctd::COOL_MIN_F);
    t.set_visual_max_temperature(ctd::HEAT_MAX_F > ctd::COOL_MAX_F ? ctd::HEAT_MAX_F : ctd::COOL_MAX_F);
    t.set_visual_target_temperature_step(1.0f);   // the thermostat takes whole degrees F
    t.set_visual_current_temperature_step(0.1f);  // room temperature comes in sixteenths
    return t;
  }

  // Fills the entity from the monitor. True when anything changed.
  bool update_from_bus_() {
    using ctd::climate_map::action_for;
    using ctd::climate_map::mode_from_status;
    using ctd::climate_map::preset_from_hold_flags;
    using ctd::climate_map::same;
    auto &m = cn::monitor();
    auto &node = ctd::node();
    const int64_t now = esp_timer_get_time();
    const bool polling = node.requests_enabled.load();
    const int64_t every_us = int64_t(node.request_every_s.load()) * 1000000;
    bool changed = false;
    auto set_float = [&changed](float &field, float value) {
      if (!same(field, value)) {
        field = value;
        changed = true;
      }
    };

    // Room temperature and humidity expire with the status (two poll intervals).
    set_float(this->current_temperature, m.stat_value(m.stat_room_f, now, polling, every_us));
    set_float(this->current_humidity, m.stat_value(m.stat_rh, now, polling, every_us));

    // Mode, setpoints and hold change only with a new status reply.
    if (m.stat_status_us && m.stat_status_us != this->last_status_us_) {
      this->last_status_us_ = m.stat_status_us;
      const Map mode = mode_from_status(m.stat_system_mode);
      if (mode != Map::UNKNOWN) {
        this->bus_mode_ = mode;
        if (this->mode != to_climate_(mode)) {
          this->mode = to_climate_(mode);
          changed = true;
        }
      }
      if (std::isfinite(m.stat_heat_sp) && m.stat_heat_sp >= 1) this->heat_sp_ = m.stat_heat_sp;
      if (std::isfinite(m.stat_cool_sp) && m.stat_cool_sp >= 1) this->cool_sp_ = m.stat_cool_sp;
      switch (preset_from_hold_flags(m.stat_hold_flags)) {
        case MapPreset::HOLD: changed |= this->set_custom_preset_(PRESET_HOLD); break;
        case MapPreset::SCHEDULE: changed |= this->set_custom_preset_(PRESET_SCHEDULE); break;
        default: break;
      }
    }
    // target_temperature shares memory with target_temperature_low, so fill them per
    // mode: cool shows the cool setpoint as its single target, everything else the
    // heat setpoint; auto shows both.
    const float low = this->bus_mode_ == Map::COOL ? this->cool_sp_ : this->heat_sp_;
    set_float(this->target_temperature_low, low);
    set_float(this->target_temperature_high, this->cool_sp_);

    climate::ClimateAction action;
    switch (action_for(this->bus_mode_, m.stat_mode, m.stat_fan_manual)) {
      case MapAction::HEATING: action = climate::CLIMATE_ACTION_HEATING; break;
      case MapAction::COOLING: action = climate::CLIMATE_ACTION_COOLING; break;
      case MapAction::FAN: action = climate::CLIMATE_ACTION_FAN; break;
      case MapAction::IDLE: action = climate::CLIMATE_ACTION_IDLE; break;
      default: action = climate::CLIMATE_ACTION_OFF; break;
    }
    if (this->action != action) {
      this->action = action;
      changed = true;
    }
    return changed;
  }

  void send_setpoint_(uint8_t command, float requested) {
    using ctd::climate_map::whole_f;
    if (command == 0x01) {
      const uint8_t v = whole_f(requested, ctd::HEAT_MIN_F, ctd::HEAT_MAX_F);
      if (v && float(v) != this->heat_sp_) ctd::set_heat_setpoint_f(v);
    } else if (command == 0x02) {
      const uint8_t v = whole_f(requested, ctd::COOL_MIN_F, ctd::COOL_MAX_F);
      if (v && float(v) != this->cool_sp_) ctd::set_cool_setpoint_f(v);
    }
  }

  void control(const climate::ClimateCall &call) override {
    using ctd::climate_map::single_target_command;
    using ctd::climate_map::switch_code_for;
    Map mode = this->bus_mode_;
    if (call.get_mode().has_value()) {
      const Map wanted = from_climate_(*call.get_mode());
      const int code = switch_code_for(wanted);
      if (code >= 0 && wanted != this->bus_mode_) ctd::set_system_mode(uint8_t(code));
      mode = wanted;
    }
    if (call.get_target_temperature().has_value()) {
      const uint8_t command = single_target_command(mode);
      if (command) {
        this->send_setpoint_(command, *call.get_target_temperature());
      } else {
        ESP_LOGW("diag", "climate: a single target temperature needs Heat or Cool mode");
      }
    }
    if (call.get_target_temperature_low().has_value()) this->send_setpoint_(0x01, *call.get_target_temperature_low());
    if (call.get_target_temperature_high().has_value())
      this->send_setpoint_(0x02, *call.get_target_temperature_high());
    if (call.has_custom_preset()) {
      const char *preset = call.get_custom_preset().c_str();
      if (std::strcmp(preset, PRESET_HOLD) == 0) {
        // Hold the setpoint the thermostat is working to now.
        const float working = cn::monitor().stat_working_sp;
        if (std::isfinite(working)) ctd::set_permanent_hold_f(std::round(working));
        else ESP_LOGW("diag", "climate: no working setpoint reported yet, hold not sent");
      } else if (std::strcmp(preset, PRESET_SCHEDULE) == 0) {
        ctd::resume_schedule();
      }
    }
    // Show the thermostat's state as it is; it changes once the thermostat confirms.
    this->publish_state();
  }

  uint32_t last_check_ms_{0};
  int64_t last_status_us_{0};
  Map bus_mode_{Map::UNKNOWN};
  float heat_sp_{NAN};
  float cool_sp_{NAN};
};

}  // namespace comfortnet_diag
}  // namespace esphome
