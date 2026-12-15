#pragma once
// Pure mapping between the thermostat's ClimateTalk values and a Home Assistant
// climate entity. No ESPHome types here, so the host tests can check every case;
// bridge_climate.h turns these into esphome::climate values.
//
// Temperatures stay in whole degrees F: the thermostat status reports its heat and
// cool setpoints in degrees F (CmdRef Table 160, bytes 9 and 10), and the setting
// commands take degrees F (CmdRef §6.4/6.5). The climate entity reports in F too.

#include <cmath>
#include <cstdint>
#include <string>

namespace ctd {
namespace climate_map {

enum class Mode : uint8_t { OFF, COOL, HEAT, HEAT_COOL, UNKNOWN };
enum class Action : uint8_t { OFF, IDLE, HEATING, COOLING, FAN };
enum class Preset : uint8_t { SCHEDULE, HOLD, UNKNOWN };

// Status "System Active Control Status" (CmdRef Table 160, byte 2):
// 0 off, 1 cool, 2 auto-cool, 3 heat, 4 auto-heat, 5 back-up (emergency) heat.
inline Mode mode_from_status(uint8_t status) {
  switch (status) {
    case 0: return Mode::OFF;
    case 1: return Mode::COOL;
    case 2:
    case 4: return Mode::HEAT_COOL;
    case 3:
    case 5: return Mode::HEAT;
    default: return Mode::UNKNOWN;
  }
}

// System Switch Modify (CmdRef §6.8, Table 27): 0 off, 1 cool, 2 auto, 3 heat.
// The codes differ from the status codes above: 4 here is back-up heat, which is
// never sent (the allow-list refuses it too). -1 = nothing to send.
inline int switch_code_for(Mode mode) {
  switch (mode) {
    case Mode::OFF: return 0;
    case Mode::COOL: return 1;
    case Mode::HEAT_COOL: return 2;
    case Mode::HEAT: return 3;
    default: return -1;
  }
}

// What the equipment is doing, from the thermostat's own demand (monitor stat_mode:
// "heat", "cool", "emergency heat" or "idle", heard on the bus) and its manual fan
// demand (1 = fan on, 0 = auto, 0xFF = not seen yet).
inline Action action_for(Mode mode, const std::string &call, uint8_t fan_manual) {
  if (call == "heat" || call == "emergency heat") return Action::HEATING;
  if (call == "cool") return Action::COOLING;
  if (fan_manual == 1) return Action::FAN;
  return mode == Mode::OFF ? Action::OFF : Action::IDLE;
}

// Status byte 15 (CmdRef Table 160): bit 0 permanent hold, bit 1 temporary hold.
// Startup and programmable holds (bits 2, 3) follow the schedule. 0xFF = not reported.
inline Preset preset_from_hold_flags(uint8_t flags) {
  if (flags == 0xFF) return Preset::UNKNOWN;
  return (flags & 0x03) ? Preset::HOLD : Preset::SCHEDULE;
}

// Which setpoint command a single target temperature changes in this mode:
// 1 = heat setpoint, 2 = cool setpoint, 0 = none (off, auto: auto uses low/high).
inline uint8_t single_target_command(Mode mode) {
  if (mode == Mode::HEAT) return 0x01;
  if (mode == Mode::COOL) return 0x02;
  return 0;
}

// A requested temperature rounded to a whole degree F and clamped to [lo, hi].
// NAN in -> 0 (callers treat 0 as "nothing to send").
inline uint8_t whole_f(float value, uint8_t lo, uint8_t hi) {
  if (!std::isfinite(value)) return 0;
  long v = std::lround(value);
  if (v < lo) v = lo;
  if (v > hi) v = hi;
  return uint8_t(v);
}

// Equal, treating two NANs as equal (for "did this field change?").
inline bool same(float a, float b) {
  return (std::isnan(a) && std::isnan(b)) || a == b;
}

}  // namespace climate_map
}  // namespace ctd
