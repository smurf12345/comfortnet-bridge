// Host tests for components/comfortnet_diag/climate_map.h (thermostat <-> climate entity).
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "../components/comfortnet_diag/climate_map.h"

using namespace ctd::climate_map;

#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) {                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);      \
      std::exit(1);                                                 \
    }                                                               \
  } while (0)

int main() {
  // Status codes (CmdRef Table 160 byte 2) -> climate mode.
  CHECK(mode_from_status(0) == Mode::OFF);
  CHECK(mode_from_status(1) == Mode::COOL);
  CHECK(mode_from_status(2) == Mode::HEAT_COOL);  // auto-cool
  CHECK(mode_from_status(3) == Mode::HEAT);
  CHECK(mode_from_status(4) == Mode::HEAT_COOL);  // auto-heat (NOT back-up heat)
  CHECK(mode_from_status(5) == Mode::HEAT);       // back-up heat shows as heat
  CHECK(mode_from_status(6) == Mode::UNKNOWN);
  CHECK(mode_from_status(0xFF) == Mode::UNKNOWN);

  // Climate mode -> System Switch code (CmdRef §6.8 Table 27). 4 (back-up heat) is never produced.
  CHECK(switch_code_for(Mode::OFF) == 0);
  CHECK(switch_code_for(Mode::COOL) == 1);
  CHECK(switch_code_for(Mode::HEAT_COOL) == 2);
  CHECK(switch_code_for(Mode::HEAT) == 3);
  CHECK(switch_code_for(Mode::UNKNOWN) == -1);
  for (uint8_t s = 0; s < 8; ++s) CHECK(switch_code_for(mode_from_status(s)) != 4);

  // Action from the thermostat's demand and manual fan.
  CHECK(action_for(Mode::HEAT, "heat", 0) == Action::HEATING);
  CHECK(action_for(Mode::HEAT, "emergency heat", 0xFF) == Action::HEATING);
  CHECK(action_for(Mode::COOL, "cool", 1) == Action::COOLING);
  CHECK(action_for(Mode::HEAT, "idle", 1) == Action::FAN);
  CHECK(action_for(Mode::OFF, "idle", 1) == Action::FAN);
  CHECK(action_for(Mode::HEAT, "idle", 0) == Action::IDLE);
  CHECK(action_for(Mode::HEAT, "idle", 0xFF) == Action::IDLE);
  CHECK(action_for(Mode::OFF, "idle", 0) == Action::OFF);
  CHECK(action_for(Mode::UNKNOWN, "idle", 0xFF) == Action::IDLE);

  // Hold flags (status byte 15).
  CHECK(preset_from_hold_flags(0xFF) == Preset::UNKNOWN);
  CHECK(preset_from_hold_flags(0x00) == Preset::SCHEDULE);
  CHECK(preset_from_hold_flags(0x01) == Preset::HOLD);  // permanent
  CHECK(preset_from_hold_flags(0x02) == Preset::HOLD);  // temporary
  CHECK(preset_from_hold_flags(0x04) == Preset::SCHEDULE);  // startup
  CHECK(preset_from_hold_flags(0x08) == Preset::SCHEDULE);  // programmable

  // Which setpoint a single target changes.
  CHECK(single_target_command(Mode::HEAT) == 0x01);
  CHECK(single_target_command(Mode::COOL) == 0x02);
  CHECK(single_target_command(Mode::HEAT_COOL) == 0);
  CHECK(single_target_command(Mode::OFF) == 0);

  // Rounding and clamping to whole degrees F.
  CHECK(whole_f(68.0f, 55, 90) == 68);
  CHECK(whole_f(68.4f, 55, 90) == 68);
  CHECK(whole_f(68.5f, 55, 90) == 69);
  CHECK(whole_f(40.0f, 55, 90) == 55);
  CHECK(whole_f(99.0f, 60, 90) == 90);
  CHECK(whole_f(NAN, 55, 90) == 0);
  // A Celsius user's 20.0 C arrives in F from Home Assistant as 68.0 F.
  CHECK(whole_f(20.0f * 9 / 5 + 32, 55, 90) == 68);

  CHECK(same(NAN, NAN));
  CHECK(same(1.0f, 1.0f));
  CHECK(!same(NAN, 1.0f));
  CHECK(!same(1.0f, 2.0f));

  std::printf("CLIMATE_MAP_OK\n");
  return 0;
}
