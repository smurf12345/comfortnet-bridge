# ComfortNet Bridge

Local Home Assistant control and monitoring for Goodman / Amana / Daikin **ComfortNet**
communicating HVAC equipment, using an ESP32 and an RS-485 module running ESPHome. ComfortNet
uses the ClimateTalk (CT-485) protocol. Other ClimateTalk-based brands have not been tested.

The bridge joins the equipment's bus **next to your existing thermostat** as a ClimateTalk
diagnostic device. It reads the thermostat and equipment status, and it can send the thermostat the
same settings changes the spec allows any diagnostic device or gateway to send: setpoints, system
mode, hold and resume schedule. Your thermostat stays in charge of the equipment. The bridge never
sends equipment demands.

Related project: [esphome-comfortnet](https://github.com/esphome-comfortnet/esphome-comfortnet), an
ESPHome ComfortNet gateway. This project is separate. Its focus is a bus node that sits next to the
thermostat and gives Home Assistant a standard climate entity.

> ## ⚠️ Read this first
> - **Unofficial and experimental.** Not affiliated with, endorsed by or supported by Goodman, Amana,
>   Daikin or the ClimateTalk Alliance. Product names are used only to describe compatibility.
>   ClimateTalk is a trademark of the ClimateTalk Alliance; ComfortNet is a trademark of Goodman.
> - **Use at your own risk.** This talks to your heating and cooling equipment.
> - **Tested on one system only** (see [Tested equipment](#tested-equipment)).

## Status

This project was split out of
[comfortnet-esp32-thermostat](https://github.com/smurf12345/comfortnet-esp32-thermostat), where it was
the "diagnostic bus node". It currently ships as an ESPHome YAML
([`diagnode/goodman-diagnode-atoms3.yaml`](diagnode/goodman-diagnode-atoms3.yaml)) with many separate
entities. Planned next:

- a native Home Assistant **climate entity**, so the standard thermostat card works out of the box;
- a **web installer** with prebuilt firmware per board, and GPIO pins set from the device settings;
- **firmware updates** through Home Assistant's standard Update entity.

## What works today (tested)

- Joining the bus as node type `1E` (diagnostic device) next to the thermostat, and staying joined.
- Reading thermostat status: room temperature and humidity, setpoints, system mode, hold state, fan.
- Reading the furnace's user menus (configuration, status, diagnostics, identification).
- Writing the heat and cool setpoints and the system mode through the furnace, each checked against
  the thermostat's next status.

Not supported: fan mode changes (the CTK thermostat refuses them) and equipment demands (by design).

## Hardware

Any ESP32 plus an RS-485 module, connected to the indoor unit's RJ11 diagnostic port or the thermostat
terminals. See **[docs/HARDWARE.md](docs/HARDWARE.md)** for parts, the wiring diagram and the meter
checks to do first.

![Wiring](docs/wiring-rj11.svg)

## Documentation

| Document | What's in it |
|---|---|
| [docs/HARDWARE.md](docs/HARDWARE.md) | Parts, RJ11 pinout, wiring rules and checks |
| [docs/DIAGNODE.md](docs/DIAGNODE.md) | Staged bring-up of the bus node, what to look for in the log, how to back out |
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | What has been learned about the protocol |
| [docs/USER_MENUS.md](docs/USER_MENUS.md) | Furnace user-menu messages |

## Tested equipment

| Role | Model |
|---|---|
| Gas furnace (bus coordinator) | Amana, ComfortNet |
| Thermostat | Goodman/Amana CTK series |

If you try it on other equipment, please open an issue with your models and a log.

## Tests

Host-side C++ tests for the bus-node logic: `sh tests/run_tests.sh` (needs a C++17 compiler; set
`CXX` to use something other than `g++`).

## Credits

Built on [comfortnet-esp32-thermostat](https://github.com/Fuzzy-Stingray/comfortnet-esp32-thermostat)
by Fuzzy Stingray, and on the public ClimateTalk 2.0 specification. Thanks also to
[esphome-comfortnet](https://github.com/esphome-comfortnet/esphome-comfortnet),
[kdschlosser/ClimateTalk](https://github.com/kdschlosser/ClimateTalk),
[kpishere/Net485](https://github.com/kpishere/Net485) and
[vesuvisian/radish](https://github.com/vesuvisian/radish).

The ClimateTalk specification is free for non-commercial use. This project is non-commercial.

## License

[MIT](LICENSE)
