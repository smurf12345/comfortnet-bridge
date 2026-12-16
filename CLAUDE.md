# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

ComfortNet Bridge: ESPHome firmware (ESP32 + RS-485) that joins a Goodman/Amana/Daikin ComfortNet
(ClimateTalk CT-485) bus **next to the real thermostat** as a Diagnostic Device (node type `0x1E`),
and exposes a native Home Assistant `climate` entity plus many sensors. It was split out of
`comfortnet-esp32-thermostat` (the "diag node"), with its history filtered over. The dashboard card is
a separate repo (`comfortnet-ctk04-card`).

Hard rules, from the design:
- The bridge never sends equipment demands, and never joins as a thermostat (`0x01`). The node type
  is limited to `0x1E`/`0x1D` in `components/comfortnet_diag/__init__.py`.
- Every outgoing frame passes the allow-list in `comfortnet_diag.h`. Thermostat settings (CmdRef
  01/02/05/06/07/08) go **to the furnace (FF)**, routed by node type, never directly to address 01.
  Each one is checked against the thermostat's next status.
- Three runtime gates, all checked in the node: `enabled` (join network, default OFF = sniffer-silent),
  `requests_enabled` (poll), `controls_enabled` (setting writes).

## Layout / architecture

- `components/comfortnet/comfortnet_monitor.h` (namespace `cn::`) is a receive-only frame decoder,
  logger and statistics module. It decodes status by the originating node type (header byte 6:
  02 furnace, 03 air handler, 05 heat pump) and learns address roles from the coordinator's node list
  (0x14). It never transmits.
- `components/comfortnet_diag/comfortnet_diag.h` (namespace `ctd::`) is the bus node. It owns the
  UART (YAML calls `ctd::start()`, **not** `cn::start()`) and feeds every frame to the monitor.
  Network layer: discovery, set address, 0x7B, 0x14, 0x05, 0x7D, ACKs ~105 ms after a frame, sends only
  when polled, waits 100 ms of bus quiet before TX, rejoins after 30 s without polls. Requests come
  from the PRIME (once after join) / FAST (every poll interval) / SLOW (hourly) lists.
- `climate_map.h` holds pure ClimateTalk ↔ HA climate mappings with no ESPHome types, so they can
  be tested on the host. `bridge_climate.h` is the `climate` platform (`climate.py`), in fixed °F,
  with custom presets Schedule/Hold. It publishes only what the thermostat confirms, never the
  requested value.
- `feedback_number.h` / `number.py`: setpoint number entities. `menu_select.h`: furnace user-menu
  select, which bridges the old and new ESPHome select APIs with `if constexpr`.
- `esphome/comfortnet-bridge-atoms3.yaml`: the single shipped device config (~1.6k lines of
  sensors and lambdas). It pulls components from `github://smurf12345/comfortnet-bridge@main`, so
  **local component edits are not built by this file**.
- `docs/PROTOCOL.md`, `docs/DIAGNODE.md` (staged bring-up), `docs/USER_MENUS.md`, `docs/HARDWARE.md`.

## Building

- The YAML needs **ESPHome ≥ 2026.11** (`min_version: 2026.11.0`, new climate API). The user flashes
  from the Home Assistant ESPHome add-on (newer than any local CLI). Avoid APIs that newer ESPHome
  deprecated: select options are `const char*`, and scheduler names are `const char*`.
- Local compile: use a scratch venv with `pip install esphome==2026.11.3`. Build
  `esphome/_local-build.yaml` (gitignored), which points `external_components` at the local
  `components/` path, or a scratch copy of the YAML with
  `source: {type: local, path: <abs path>/components}`. It needs `esphome/secrets.yaml` (gitignored).
  ESPHome 2026 rejects an all-zeros API key, so use a random key in scratch copies.
- After changing components, push to `main` for device builds to pick them up, and delete
  `esphome/.esphome/external_components` to clear ESPHome's clone cache.

## Tests

There is no `tests/` directory in the repo; the user removed it in c865622. Don't re-add it unless
asked. To run the old host suite, restore it to a scratch dir with `git archive c865622^ tests | tar
-x -C <scratch>/t`, copy `components/` next to it, and run `sh tests/run_tests.sh` with `CXX` set to a
C++17 compiler (e.g. `zig c++`, with `-UNDEBUG`, because zig defines NDEBUG at -O1 and asserts
vanish). Some fixtures there are stale (diag_test.cpp:818 big-endian CFM). The test Bus feeds frames
only to the node, not to `cn::monitor()`, so simulate sniffed data by setting monitor fields.

## Releases

`.github/workflows/release.yml`: every push to `main` touching `components/**` or the AtomS3 YAML
creates a CalVer tag `YEAR.MONTH.PATCH` (no `v`). It attaches a stamped YAML with `project.version`
set and `@main` replaced by `@<version>`. Keep the YAML's `    version: dev` line and the
`github://smurf12345/comfortnet-bridge@main` source string intact, because the workflow's `sed` and
`grep` checks depend on them.

## Protocol references

ClimateTalk spec facts: use the local, gitignored Markdown index at
`../comfortnet-esp32-thermostat/spec-ref/INDEX.md` (`lookup/` for node types, message types,
commands and MDIs). Don't open the source PDFs, and never commit or link `spec-ref/` from tracked docs
(copyrighted). Tested system: Amana gas furnace (coordinator FF, node type 02) + CTK thermostat at 01;
the bridge is usually given address 02.
