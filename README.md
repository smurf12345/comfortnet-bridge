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
the "diagnostic bus node". It ships as an ESPHome YAML
([`esphome/comfortnet-bridge-atoms3.yaml`](esphome/comfortnet-bridge-atoms3.yaml)) and needs
**ESPHome 2026.11 or later**.

The thermostat appears in Home Assistant as a **climate entity** (for example
`climate.comfortnet_bridge`), so the standard thermostat card works out of the box: room temperature
and humidity, mode (Off / Heat / Cool / Heat-Cool), heat and cool setpoints, what the system is doing,
and Schedule / Hold presets. The climate entity is new and has not been tested on hardware yet.

Planned next:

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

## Install

Today the bridge is installed with the **ESPHome Device Builder** (the ESPHome add-on in Home
Assistant, or the `esphome` command line). A one-click web installer is planned.

1. **Wire it first, but leave the bus unplugged.** Follow [docs/HARDWARE.md](docs/HARDWARE.md) and
   do the meter checks.
2. **Add the secrets.** In the ESPHome Device Builder, open **Secrets** (top right) and add the keys
   from [`secrets.example.yaml`](secrets.example.yaml): Wi-Fi, an API encryption key and an OTA password.
3. **Create the device.** Click **+ New device**, name it `comfortnet-bridge`, and pick **ESP32-S3** (or your
   board's chip). Then click **Edit** on the new device, and replace everything in it with the contents
   of [`esphome/comfortnet-bridge-atoms3.yaml`](esphome/comfortnet-bridge-atoms3.yaml).
4. **Adjust for your hardware** near the top of the YAML:
   - `device_name` / `friendly_name`: the name Home Assistant will show (default `comfortnet-bridge` /
     "ComfortNet Bridge"). `device_name` must match the name you gave the device in step 3.
   - `comfortnet_diag:` `tx_pin` / `rx_pin`: your board's pins (AtomS3 + Atomic RS-485 Base: TX GPIO6,
     RX GPIO5).
   - `esp32:` `board` / `variant`: your board (for example `esp32dev` and `esp32` for a DevKit).
5. **Install.** Click **Install**. The first time, choose **Plug into this computer** (USB). Later
   updates can go over Wi-Fi.
6. **Add it to Home Assistant.** It is discovered automatically: **Settings → Devices & services →
   ESPHome → Configure**, and enter the API key from step 2.
7. **Bring it up in stages.** After installing, the bridge only listens: **Bus node: join network**
   starts **OFF**, and nothing is transmitted until you turn it on. Connect it to the bus, then follow the
   [staged bring-up](docs/DIAGNODE.md#staged-bring-up): listen, join, read, and only then (optionally)
   allow setting writes.
8. **Use the thermostat card.** With **Bus node: join network** and **Bus node: poll thermostat status**
   ON, the climate entity shows the thermostat's state and can change it. **Thermostat: allow setting
   writes** (under the device's Configuration entities) is ON by default; turn it OFF to make the bridge
   read-only.

The YAML pulls the firmware components straight from this repository (`github://smurf12345/comfortnet-bridge@main`),
so you only need the one file.

**Updating:** click **Install** again in the ESPHome Device Builder. It downloads the latest components
from this repository and updates the device over Wi-Fi.

**Coming from comfortnet-esp32-thermostat's diag node?** Keep your device's existing `device_name` and
`friendly_name` (for example `goodman-sniffer`), so Home Assistant keeps its entities and history. The
only other change is the `external_components` source: `github://smurf12345/comfortnet-bridge@main`.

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
