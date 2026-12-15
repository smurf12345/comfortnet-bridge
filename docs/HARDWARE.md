# Hardware and wiring

ClimateTalk Bridge needs any ESP32 board and an RS-485 transceiver module, connected to the
equipment's ClimateTalk (CT-485) bus. Bus timing is handled on the ESP32 itself, so the board
only needs Wi-Fi and one free UART.

## Parts

| Option | Board | RS-485 module | Notes |
|---|---|---|---|
| **Tested** | M5Stack AtomS3 | M5Stack Atomic RS-485 Base | Plugs together. Auto-direction, not isolated. RX = GPIO5, TX = GPIO6 |
| Isolated | ESP32 DevKit (any) | Waveshare TTL TO RS485 (B) | Galvanically isolated, auto-direction, 120 Ω switch |
| Generic | ESP32 DevKit (any) | MAX3485 / SN65HVD3082 breakout | Needs a DE/RE pin (set "DE pin" in the device settings) |

You also need an RJ11 (6P4C) cable, or three wires to the thermostat terminals. Power the ESP32 from a
USB wall charger.

## Wiring

![ESP32 + RS-485 module to the furnace RJ11 diagnostic port](wiring-rj11.svg)

### Where to connect

ClimateTalk equipment can have a **4-pin RJ11 diagnostic port** on the indoor control board (furnace
or air handler). It carries the whole bus, so it is the easiest place to connect. The CT-485 Physical
Specification (§5.4, Fig. 9) gives the plug's pins, front view, positions 6 to 1, left to right:

| Plug position | Pin | Signal | Connect to |
|---|---|---|---|
| 6 | — | empty | — |
| 5 | **R** | 24 V AC | **Nothing. Never connect R.** |
| 4 | **1** | data A+ | module **A+** |
| 3 | **2** | data B− | module **B−** |
| 2 | **C** | 24 V AC common | module's bus-side **GND** |
| 1 | — | empty | — |

Looking into the jack on the board, the order is mirrored, and consumer phone cords can swap or
drop pairs. **Always confirm with a meter** before connecting the module (see below).

You can also connect in parallel at the **thermostat terminals 1, 2 and C** (at the thermostat or at the
indoor unit's thermostat terminal strip) instead of the RJ11 port.

### Rules for a device tapped onto the bus

The specification (§4.3, §9.1, Annex A) allows a local device on the bus only if it:

- has **no termination resistor**. The indoor and outdoor units already terminate the bus, so turn the
  module's 120 Ω switch or jumper **off**.
- has **no bias resistors, or bias of 4.7 kΩ or more**. The indoor unit biases the bus.
- is connected with a cable of **6 ft (1.8 m) or shorter**.
- uses **C as the data ground**.

The spec also requires every CT-485 device to protect its transceiver against R being shorted to a data
line: a 4.7 Ω resistor and a 140 mA PTC fuse in series on A and on B, and a 7 V TVS diode from each line to
C. Hobby modules often have only part of this. If yours has none, add it, or at least never work on
the wiring with the equipment powered.

### Check with a meter before plugging in

With the equipment powered and the module **not** connected:

| Measure | Expect | Tells you |
|---|---|---|
| R to C | about 24 V AC | which conductor is R, and so the orientation |
| 1 to 2 | more than 0.2 V DC, system idle | the data pair is live and biased |
| C to chassis | less than 1 V AC | C is grounded as the spec expects |

Mark the conductors on your cable once you have found them.

### ESP32 to the module

| Module | ESP32 |
|---|---|
| VCC | 3V3 (or 5 V, see the divider note) |
| GND | GND |
| DI / RXD | **TX pin** |
| RO / TXD | **RX pin** |
| DE/RE (only on modules without auto-direction) | **DE pin** |

The pins are set during setup and can be changed later from the device settings in Home Assistant.

**5 V modules:** a module powered from 5 V drives RO/TXD to about 5 V, and ESP32 pins are **3.3 V only**.
Power it from 3V3, or divide RO/TXD down:

```
module RO/TXD ──[10 kΩ]──┬── ESP32 RX pin
                         │
                      [20 kΩ]
                         │
                        GND
```

### Power and grounding

- Power the ESP32 from USB. **Never wire R (24 V AC) to the ESP32 or to the module**, including the
  M5Stack base's power terminal, which is a DC input.
- On a **non-isolated** module (such as the Atomic RS-485 Base), the ESP32's GND is tied to C. Use a wall
  charger, not a laptop, while it is connected to the equipment.
- On an **isolated** module, connect C to the bus-side GND terminal, and the logic-side GND to the ESP32.
