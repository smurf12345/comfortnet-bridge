# ComfortNet / ClimateTalk protocol notes

These notes come from the public ClimateTalk 2.0 specification and from receive-only captures on a Goodman MBVC2000AA-1AD air handler, a DSZC180361AE heat pump and a CTK02AA thermostat. Where the captures and the spec disagree, the captures win, because they show what this equipment actually does.

Hex bytes are written `AA BB`. Percentages are encoded as **demand × 2** (0–200 = 0–100 % in 0.5 % steps).

## Physical layer

- **RS-485, 9600 baud, 8N1**, on terminals **1 (A+)** and **2 (B−)**. **R / C** carry 24 VAC power.
- The equipment terminates the bus. Leave your RS-485 module's 120 Ω terminator **off** on a real system, and on only for a two-device bench setup.
- Half duplex. Every device waits at least **100 ms** of bus silence before replying. The air handler and heat pump reply at ~105 ms; the CTK02 replies anywhere from 107 to 460 ms.

## Frame format

```
 0    1    2       3      4  5     6          7     8       9     10 … 10+len-1   last 2
dst  src  subnet  send   send     source     msg   packet  len   payload          checksum
                  method params   node type  type  number
```

Example, the thermostat (01) asking the air handler (FF) for its status:
`FF 01 02 02 03 00 01 02 20 00 FB 2E`.

- **Subnet** is `02` on every frame of this system.
- **Checksum:** a Fletcher-style sum starting at `a = 0xAA, b = 0`. For every byte of the frame, *including* the two checksum bytes: `a = (a + byte) % 255; b = (b + a) % 255`. The frame is valid when both end at 0.
- Replies set bit 7 of the message type: `02` get-status gives the reply `82`, and `03` control gives the ACK `83`.

## Addresses and node types

| Address | Device | Node type |
|---|---|---|
| `FF` | Air handler: the bus **coordinator** | `03` |
| `01` | Thermostat | `01` |
| `02` | Heat pump | `05` |
| `00` | Unaddressed / broadcast | |

These are examples, not fixed address-to-role rules. Message `14` supplies a node-type
byte for the coordinator and each address in order; the monitor uses it to label nodes.
For example, `02 01 1E` means coordinator type `02`, thermostat type `01`, and a
Diagnostic Device at address `02` (`1E`). The air handler hands out addresses. It holds
`01` for the thermostat even while no thermostat is connected: it keeps polling `01`
every ~10 s indefinitely.

## Joining (what the thermostat must answer)

Captured from the CTK02 at a cold start. The thermostat joins in about 3–4 s.

| Coordinator sends | Thermostat replies |
|---|---|
| Discovery `79` (broadcast, filter `01`) | `F9`: node type `01` + 8-byte MAC + 8-byte session ID |
| Set address `7A` (address `01`, subnet `02`, echoes the ID) | `FA` echo, then **generate a new session ID** and use the new address |
| Get node ID `7B` | `FB` with MAC + session |
| Node list `14` (e.g. `03 01 05 …`) | `94` echo of the same payload |
| Message `05` (`03 00 00 00`, or `05 00 00 00` relayed from the heat pump) | `85` with payload `AC 06` |
| Shared data `10` / shared-data sector `7D` (model and serial blocks, up to 173 bytes) | `90` / `FD` echo of the same payload |
| Poll `00` (about every 0.7 s) | ACK, ~105 ms after the poll ends |

After joining, the CTK02:
1. asks for the air handler's status (`02`) and config (`01`), and the heat pump's config;
2. sends **DEHUMIDIFY 0 %** and **FAN manual 0 %**;
3. from then on, asks the heat pump for its sensor data (`07`, which includes outdoor temperature) about every 60 s.

Requests to the heat pump go thermostat → `FF` → `02` and come back the same way: the air handler relays them.

### A second node next to the thermostat (diagnostic device)

Seen on an Amana gas furnace bus (furnace control = coordinator, status node type `02`; its
network-layer frames carry node type `A5`, "network coordinator"):

- Once the thermostat has joined, the coordinator keeps broadcasting discovery about every 13 s with
  **filter `00`** (any node type): `00:FF:00:00:00:00:A5:79:20:01:00:3B:D9`, followed by ~3.8 s of
  silence for the replies. At a cold start, before it has a thermostat, the filter is `01`.
- Its poll cycle is: poll `01`, poll `01`, one probe poll to `02` or a rotating unused address
  (`03`, `04`, `0A`–`0F`, …), then ~3.2 s idle.
- Requests are routed by node type: send method `02`, parameter 1 = target node type. The thermostat
  asks the furnace for status with `FF:01:02:02:02:00:01:02:20:00:03:28`.

`components/comfortnet_diag` uses this to join as node type `1E` (Diagnostic Device; `1D` is Gateway)
asks the thermostat for status: `FF:<addr>:02:02:01:00:1E:02:20:00:cs:cs`, and reads its configuration
with message type `01` on the same route. The thermostat's status reply (`82`, node type `01`) carries
fields per CmdRef Table 160, after the 2-byte reply header: humidification setpoint at MDI offset 4
and de-humidification setpoint at offset 5 (`0` means "Not Enabled" for both), working setpoint at
offset 6, display temperature at offsets 7–8, heat/cool setpoints at offsets 9/10, clock day of week
(`0` = Monday) / hour / minute / second at offsets 11–14, year/month/date at offsets 25–27, and room
humidity at offset 28 (`0xFF` = unknown for the clock fields). Thus, for the captured `00 1F ...`
payload, raw bytes `p[9..10]` are the display temperature; `p[14..15]` are clock hour/minute, not
temperature. On the CTK02 the hour and day of week are correct, the minute was seen up to 4 minutes
off the real time (it may be refreshed only every few minutes), the second is always `00`, and
year/month/date are sent as `00` rather than `FF`. The diagnostic node exposes the clock, the date
bytes and the offset from Home Assistant time so this can be checked over time.

The thermostat configuration reply (`81`) reports the display unit in bit 5 of MDI byte 10
(`1` = Fahrenheit, `0` = Celsius), matching `ThermostatMDI.scale` in
[kdschlosser/ClimateTalk](https://github.com/kdschlosser/ClimateTalk/blob/master/climatetalk/mdi/thermostat.py).
The diagnostic node reads this once when polling starts and refreshes it every 10 minutes. The
unit-selection bit does not by itself establish the numeric encoding of the two status bytes. The
Python MDI exposes `display_temp`, but its conversion has not been verified against this thermostat's
capture; the monitor therefore exposes the raw word, logs nearby fields, and leaves the Fahrenheit
sensor unavailable until calibrated. See [DIAGNODE.md](DIAGNODE.md) for the on-equipment example.

## Message type `03`: thermostat settings and equipment demands

The payload layout depends on the command family. Thermostat setting commands (`01`, `02`, `05`,
`07`, etc.) are not equipment-demand commands (`62`–`69`); do not apply the demand refresh-byte
interpretation to setting commands.

### Thermostat settings

Command codes and payloads are from the ClimateTalk Command Reference §6.4–6.10 (Tables 20–30). The
HVAC profile (§9.1.1, Table 6) requires a thermostat to accept these commands from a diagnostic or
gateway device. The diagnostic node implements these six commands, with a separate write-enable switch
that is OFF by default:

| Payload command | Meaning | Data byte |
|---|---|---|
| `01 00` | Heat setpoint | Fahrenheit degree, whole number |
| `02 00` | Cool setpoint | Fahrenheit degree, whole number |
| `05 00` | System switch | Off `00`, Cool `01`, Auto `02`, Heat `03` |
| `06 00` | Permanent setpoint + hold (§6.9) | Fahrenheit degree for the **current** mode's setpoint |
| `07 00` | Fan key selection (§6.10) | Auto `00`; On `01` **plus** a % demand byte: `07 00 01 32` (25 %) |
| `08 00` | Hold override (§6.11) | `00` only: hold off, back to the schedule ("resume schedule") |

The payload is **three bytes**: the command code (low byte first), then the data byte. Setpoints are
plain whole °F, the same encoding as status MDI bytes 9/10. Example: 64 °F heat is `01 00 40`.

**Fan exception.** Fan On carries the optional Fan Definition byte (% demand, 0.5 % steps), so its
payload is four bytes. The CTK thermostat refused the three-byte `07 00 01` with a `52 55 54` reply
(not an echo or `AC 06`) and did not turn the fan on. When Fan On is pressed on its own screen it
sends the furnace `66 00 A0 00 32 C8` (manual fan, 25 %, 10-minute refresh), and Auto sends
`66 00 00 00 00 C8`; the node uses the same 25 % (`32`). Fan Auto stays `07 00 00`.

This thermostat leaves status MDI byte 30 (Fan Mode Setting) at `0` even while its fan is on, so
the fan setting is read from its manual (`66`, fan mode `00`) demands to the furnace instead:
demand above 0 % = On, 0 % = Auto.

Subordinates may only send to the coordinator (Networking Spec §6.3). So the frame goes to `FF`
with send method `02` (route by node type), send parameter `01` (thermostat) and parameter 2 `00`,
the same routing as the get-status reads. The coordinator link-ACKs it, forwards it, and relays the
thermostat's `83` reply. Per CmdRef §5.3, that reply is an echo of the payload, the command code
alone, or `AC 06`. Afterwards, check the result with a get-status (CmdRef §6.4: "Verification … is
done with a Get Status request").

Example with the diagnostic node at address `03`, 64 °F heat:
`FF 03 02 02 01 00 1E 03 20 03 01 00 40` (checksum omitted).

> **Earlier mistake (fixed 2026-12-15).** The first firmware copied the layout of
> `kdschlosser/ClimateTalk` (`commands.py` pads an extra `00` before the value) and addressed
> thermostat `01` directly with send method `0`: `01 03 02 00 00 00 1E 03 20 04 01 00 00 40`.
> The thermostat read the `00` as the setpoint and showed **40 °F** for a 64 °F request, ignoring
> its 55 °F installer minimum (probably clamping 0 to its built-in floor). The coordinator never
> got a reply to its poll, and the frame was resent on the next polls, so the coordinator dropped
> the node. The BCD theory tried at the time (commit 29d4dec, reverted) was a red herring.

Limits: heat 55–90 °F (the thermostat's installer minimum is 55, and network writes bypass it), cool
60–90 °F. System mode excludes backup/emergency heat.

`06` sets the active setpoint and places the thermostat in HOLD, so its schedule stops changing it
(`01`/`02` change the setpoint only until the next program period). The spec does not say whether it
applies to heat or cool; it is the current mode's setpoint. While the system is Off the thermostat ACKs
it and ignores it (§6.9). So the node applies the heat or cool limits according to the last reported
system state, and refuses the command while the system is Off or before any status has arrived. Check it in the status:
working setpoint (MDI byte 6) equals the value, and Permanent Hold (byte 15, bit 0) is set. Byte 15
bits 1–3 are temporary, startup and programmable hold.

`08 00 00` (Hold Override, disable) cancels a hold so the schedule takes over again. HVAC profile §9.1.1.3
describes Hold Override as returning "the setpoint to the temperature per the thermostat schedule".
Only `00` is allowed, because `06` already sets a hold. The node confirms it when neither the permanent
nor the temporary hold bit (byte 15 bits 0–1) is set. `3D` (Hold Release, for holds after a power failure) is not sent. `5E` (humidification) is not a CmdRef command
code and is not sent.

**Humidity setpoints are read-only.** CmdRef documents no command for changing the humidification
or de-humidification setpoint: its setpoint commands (`01`, `02`, `06`) are temperature only, `62`/`63`
are equipment demands, and `5A` only enables or disables the function. A capture taken while the humidify
setpoint was changed from 50 % to 40 % at the CTK02 (2026-12-15) showed no frame from the thermostat; the
new value appeared only in its next status reply (MDI byte 4 `32` → `28`). So the bridge reports both
setpoints and never writes them, until a way to write them is found. The `5A` configuration command is not sent either.

### Equipment demands

Demand payload: `<command> 00 <refresh> <demand> [extra]`

| Command | Meaning |
|---|---|
| `62` | Dehumidify |
| `63` | Humidify |
| `64` | Heat (heat pump) |
| `65` | Cool |
| `66` | Fan: `66 00 <refresh> <fan mode> <demand> [rate]` |
| `67` | Back-up / emergency heat (strips) |
| `68` / `69` | Defrost heat / aux heat |

- **Refresh byte `60` = 6 minutes**: high nibble in minutes, low nibble in 1/16 minute. If a demand isn't re-sent within that time, the equipment drops it. The CTK02 re-sends every **5 minutes** and restarts the timer after each change. This is the built-in failsafe: if the thermostat dies, heating and cooling stop within 6 minutes.
- **Two-stage values:** `3C` = 30 % = **stage 1**, `78` = 60 % = **stage 2**.
  - On this heat pump, heat 30 % gives compressor 50 % / blower 850 CFM, and 60 % gives compressor 100 % / 1250 CFM.
- **Changes are sent immediately.** Shutting off **steps down** through the stages, about 3 s apart: `78 → 3C → 00`.
- Heat and cool are never sent non-zero at the same time.
- The heat pump **echoes** control commands back to the thermostat (via the air handler). That echo confirms the command arrived.
- **Fan modes** in `66`: `00` manual (thermostat), `01` cool, `02` heat, `03` aux, `04` emergency, `05` defrost.
  - The thermostat only sends **manual** fan (25 / 50 / 75 % gives 500 / 1000 / 1500 CFM on a 2000 CFM air handler).
  - **During a heat or cool call the heat pump sets the blower itself.** It sends its own `66` commands to the air handler: heat stage 1 `55` (42.5 %, 850 CFM), stage 2 `7D` (62.5 %, 1250 CFM), post-run `2A` (21 %, 420 CFM) for about a minute.
  - During emergency heat the air handler runs its own 60 % / 1200 CFM.

Examples:
```
65 00 60 3C        cool stage 1
64 00 60 78        heat stage 2
66 00 60 00 64     fan manual 50 %
67 00 60 3C        emergency heat 30 %   (the strips on this system are a single ~10 kW step either way)
62 00 60 C8        dehumidify 100 %
```

These are thermostat-to-equipment demands and are not enabled by the diagnostic node's setting-write
switch.

## Dehumidify

Confirmed live with the CTK02 (cool stage 1, outdoor ~62 °F):

| Thermostat dehumidify | Heat pump → air handler fan | Airflow |
|---|---|---|
| `62 00 60 C8` (100 %) | `66 00 60 01 48 0F` (cool, 36 %) | **720 CFM** |
| `62 00 60 00` (0 %) | `66 00 60 01 55 0F` (cool, 42.5 %) | **850 CFM** |

- 720 / 850 = 85 %: the reduced airflow the manual gives for cooling with dehumidify. The change applied at the heat pump's next fan update, about 75 s later.
- **The heat pump does the reduction.** The air handler's status bytes for dehumidify demand/actual stayed at 0 % throughout. To tell whether it's working, watch the heat pump's fan request or the CFM.
- In cool mode the CTK02 sends dehumidify **before** the cool call (about 30 s ahead), refreshes both every 5 minutes, and sends dehumidify even between cooling runs. In heat mode it also sends 80–90 %, which the equipment ignores.
- Equipment settings: the heat pump's **Cool Set-Up → DEHUM = ON**, set from the thermostat's installer menu (see the user menu below). Air handler DIP S7 appears to matter only in legacy 24 V mode: flipping it changed nothing on the bus.
- Turning the heat pump's DEHUM menu off in the middle of a call did not change airflow in that call.

## Status replies (`82`)

Payload starts with `00 <length>`, then the data bytes.

**Air handler (node type `03`, 20 bytes):**

| Byte | Field |
|---|---|
| 0 / 1 | Critical / minor fault code |
| 2 | Heat demand |
| 3 | Fan mode (see above) |
| 4 / 5 / 6 | Fan demand ×2 / fan rate / fan delay |
| 7 / 8 / 9 | Defrost / emergency heat / aux heat demand |
| 10 / 11 | Humidify / dehumidify demand |
| 12–13 | **Airflow, CFM** (16-bit little-endian, e.g. `52 03` = 850) |
| 14 / 15 | Heat actual / fan actual |
| 16 / 17 | Fan rate actual / fan delay remaining |
| 18 / 19 | Humidify / dehumidify actual |

**Heat pump (node type `05`, 12 bytes):**
- 0 / 1: critical / minor fault
- 2 / 3: heat / cool demand
- 4: dehumidify demand
- 5 / 6: heat / cool actual
- 7: defrost
- 8 / 9 / 10: fan demand / rate / delay
- 11: dehumidify actual

The heat pump's status is only polled at some times. During cooling the heat pump polls the air handler instead, so heat-pump values can go stale.

**Gas furnace (node type `02`, 22 bytes, CmdRef Table 161):** like the air handler, plus a cool
demand and a cool actual: 0 / 1 faults, 2 / 3 heat / cool demand, 4 fan mode, 5 / 6 / 7 fan demand /
rate / delay, 8 / 9 / 10 defrost / emergency / aux, 11 / 12 humidify / dehumidify demand, 13–14
**airflow** (little-endian), 15 / 16 / 17 heat / cool / fan actual, 18 / 19 fan rate / delay
remaining, 20 / 21 humidify / dehumidify actual. Percentages are value / 2. The CTK thermostat reads
it about once a minute (`FF <- 01`, hdr `02 02 00`, message `02`), so a sniffer sees it without
asking. Seen live: humidify demand `C8` and humidify actual `C8` (100 %) during a humidify call,
heat demand 50 % with heat actual ramping 35 % → 50 %, and blower actual × blower max airflow
(2,200 CFM) = the reported CFM.

**Thermostat (node type `01`, 31 bytes, CmdRef Table 160):** byte 2 is the operating state, which
differs from the system-switch command codes: 0 off, 1 cool, 2 auto (cooling), 3 heat, 4 auto
(heating), 5 backup heat. Bytes 4 / 5 / 28 (humidification setpoint, dehumidification setpoint, RH)
use 0 for "not enabled". Bytes 16–17 are minutes left on a timed temporary hold, and 29 is away
mode. The CTK leaves bytes 16–27 (hold time, requested demands, date) at 0, and its seconds byte (14)
is always 0: its clock has whole-minute resolution.

**Setpoint bytes 6 and 9 are not the setpoint in use (CTK, 2026-12-19, needs more testing).** The
spec calls byte 6 the working setpoint and byte 9 the heat setpoint. On the tested CTK, in Heat
mode on a schedule with no hold, both read the **lower of the current and the next period's heat
setpoint**, while the thermostat holds the current one (and the Honeywell cloud reports it):

| Weekday period (heat) | Next period | Bytes 6 / 9 |
|---|---|---|
| Wake 06:00, 68 | Leave 67 | 67 |
| Leave 08:00, 67 | Return 68 | 67 |
| Return 16:00, 68 | Sleep 64 | 64 |
| Sleep 20:45, 64 | Wake 68 | 64 |

Weekend Wake 08:45, 68 (next Sleep 20:45, 65) read 65. Hold flags (byte 15) stayed 0. The one
exception: right after the user edited the schedule (weekend Sleep 65 -> 66) and the bridge
restarted, the bytes read the true 68 until the next period change (20:45 -> 66, correct), and then
stayed 66 when Wake 68 began. Still to check: holds, Cool and Auto mode, the early warm-up.
Setpoint writes (`01`, `06`) still work: a confirmed write changes the setpoint in use.

The bridge names byte 9 "Next scheduled setpoint" (accurate only when the next period is cooler).

**Thermostat config reply (`81`): only 9 data bytes on the CTK.** Captured 2026-12-20:
`FF:01:02:02:01:00:01:81:20:0B` + `00:09:F2:21:5A:00:46:01:06:D0:07`. A config reply is a list of
DB ID blocks (tag, length, data; Generic spec §7.2), and this one holds a single tag-0 block of 9
bytes. That is not the Table 150 layout (33 bytes for tag 0, 112 more for the tag-1 schedule); it
looks like the furnace's own config layout (the furnace answers `00:09:FF:F1:56:03:78:01:0C:98:08`,
where `78` = 120 kBTU and `98 08` = 2200 CFM, little endian; the CTK's `D0 07` would be 2000). So
the CTK reports no schedule, no filter time and no display-scale flag this way: the bridge's
display scale has always read "unknown", and **Filter timer** shows "not reported by thermostat".
This CTK's filter reminder is calendar based and stays on the thermostat.

**Experiment: DMA read (`1D`, reply `9D`; CmdRef §5.15, API Tables 32-34).** Payload: MDI code
(01 config, 02 status, 07 sensor, 0E identification), MDI packet ID, start DB ID (1 = first byte),
range (bytes after the first; 0 = one byte). The packet ID is taken to be the Table 150 DB ID tag,
so packet 1 would be the schedule. Thermostats are not required to support it (HVAC profile §9.1.1
lists control commands only). The **Thermostat: DMA read probe** button sends one-shot reads to the
thermostat and logs each reply raw as `DMA READ REPLY`. A failed DMA read does not count towards the
read pause.

**First probe on the tested CTK (2026-12-20): refused.** Config packet 0 (DB 1+32) was answered
with the 4 bytes `54:55:54:75`, packet 1 (DB 1+111) with `54:54:54:3A`: the same junk reply the CTK
gives to the fan command 07 (`52:55:54:67`), as long as the request and no data. The coordinator
relayed both normally and the bus stayed healthy. Those reads asked for more bytes than exist (the
CTK's config MDI holds 9), so the refusal may mean "out of range" rather than "no DMA".

**Second probe (small, in-range reads).** The button now sends seven one-byte or two-byte reads:
status DB 1 (critical fault), DB 0 (the 0-based numbering the ECM motor spec's examples use),
DB 7 (working setpoint, Table 160 byte 6) and DB 10-11 (heat and cool setpoint, bytes 9-10), then
config, identification and sensor DB 1. Every status reply is compared with the same bytes of the
last Get Status reply, logged as `DMA READ: Get Status has .. at DB ID ..: MATCH (bare data)`,
`MATCH (after 4-byte echo)` or `no match`. The allow-list takes only MDI 01/02/07/0E, packet 0,
DB ID 0-31 and at most 4 bytes. What DMA could give if it works: the same MDI bytes as the Get
messages, one byte at a time. If the CTK answers DMA from live memory while its status message
goes stale (see the setpoint notes above), a DB 7 read would give the true working setpoint.

**Second probe result (2026-12-20 15:51, c64927c): the CTK does not implement DMA.** Every reply
is the 4-byte request payload with each byte XORed with `0x55`, whatever the MDI, DB ID or range:
status DB 0 `02:00:00:00` -> `57:55:55:55`, DB 7 `02:00:07:00` -> `57:55:52:55`, DB 10+1
`02:00:0A:01` -> `57:55:5F:54`, config DB 1 `01:00:01:00` -> `54:55:54:55`. The first probe's
replies follow the same rule (`01:01:01:6F` -> `54:54:54:3A`), and so does the CTK's answer to the
fan command 07 (`52:55:54:67` XOR 55 = `07:00:01:32`). So a reply that XORs back to the request is
this thermostat's way of saying "message not supported", and carries no data. DMA gives nothing on
this CTK. Of the documented reads it answers only Get Status, Get Configuration and the user menus.
The bus stayed healthy (thermostat answered 116/116 polls).

The probe button and the bridge's DMA sending code (and its `1D` allow-list entry) were removed
afterwards; the bridge no longer sends DMA reads. The monitor still logs any `9D` reply it
overhears from other nodes as `DMA READ REPLY`.

## Set Diagnostics (`05`): the fault on the thermostat's screen

The equipment tells the thermostat about an active fault with message `05` (CmdRef §5.5):
`<node type> <major code> <minor code> <message length> <message, up to 15 ASCII characters>`. `FF`
in a code byte means "no code to show". All zeros clear it. The thermostat answers `85` with `AC 06`.

The furnace here sends `02 00 00 00` (no active fault) to the thermostat every 5 minutes. The bridge
shows it as **Indoor unit active fault** ("none", or e.g. "B4 MOTOR TRIPS (major 0B)"), and it also
turns on **Equipment fault active**. The furnace's stored fault list is a different thing: it comes
from its Diagnostics user menu (**Indoor unit diagnostic faults**).

## Outdoor temperature (sensor reply `87` from the heat pump)

Bytes 2–3 of the payload are a 16-bit little-endian value:
- bit 15 = valid;
- bit 14 = negative;
- bits 13–4 = whole °F;
- bits 3–0 = sixteenths.

Example: `00 02 47 83` → `0x8347` → 52 + 7/16 = **52.4 °F**.

The sensor sits on the outdoor unit and reads high in direct sun, by as much as 20 °F in the morning.

## Config replies (`81`)

- **Air handler** `00 08 F0 20 02 00 09 01 D0 07`:
  - variable-speed fan;
  - heat stages `20`;
  - blower size `09`;
  - **max airflow `07D0` = 2000 CFM**.
- **Heat pump** `00 05 02 22 02 01 06 …`:
  - 2 fan speeds;
  - **2 heat / 2 cool stages** (`22`);
  - dehumidify capable;
  - **tonnage `06` = 3.0 tons** (half-ton units).

## User menu (`41` get / `42` set)

The thermostat's installer menus for equipment settings are read and written over the bus. Example, the heat pump's Cool Set-Up page:

- **Get** `41`: `01 06 00 00 00 F0`. The reply `C1` (163 bytes) is the whole page as text.
  - Menu tags include `E8` = selected, `E1` = editable, `E2` = automatic, `E5` = editable concatenated options, and `E0` = separator.
  - `01 00 00 00 00 F0` returns the list of menus.
- **Set** `42`: `01 06 05 55 00 <option> AA`, where the option is a 1-based index.
  - For DEHUM: `01` = ON, `02` = OFF.
  - The heat pump answers `C2` (echo + `06`), and the thermostat reads the page back about 10 s later.

```
CL SETUP
CL TRM : -10% -8% -6% -4% -2% [0%] 2% 4% 6% 8% 10%
CL PRFL: A B C [D]
CL ON  : [5] 10 20 30
CL OFF : [30] 60 90 120
DEHUM  : [ON] OFF
```

This firmware supports read-only wildcard and specific-Main-Menu fetches for node types
`01`, `02`, `03`, and `05`. The wildcard level-1 fetch is `41` with payload
`01 00 00 00 00 F0`; a specific Main Menu replaces the second byte with `01..0A`.
It does not send `42`; menu writes
remain disabled until selected menu values, child indexes, and confirmation behavior are verified.
See [USER_MENUS.md](USER_MENUS.md) for the current captured furnace/thermostat menu inventory and
payload decoding caveats.

## Behaviour without a thermostat

- With no thermostat, the system **runs nothing**: there is no fallback heat, matching the spec, where freeze protection is listed as "future".
- The air handler stays coordinator, keeps discovery running, and keeps polling address `01`.
- A thermostat can join at any time and will be given `01` again.

## Timing reference (this system)

| Item | Value |
|---|---|
| Poll interval to the thermostat | ~0.7 s; ~3 s gap after each discovery broadcast (every ~6 s) |
| Reply turnaround | Equipment 104.8–105.2 ms; this firmware 105 ms; CTK02 107–463 ms |
| Unanswered-poll limit (spec) | 3 s |
| Demand refresh | every 300 s (timeout 360 s) |
| Step-down gap | ~3 s per stage |
| Heat pump blower run-on after heat off | ~37 s at 420 CFM, then off |

## Equipment protections (from the manuals)

- Heat pump short-cycle fault (`03`): the last 4 cycles each under 3 minutes. The firmware's minimum run and off times are 5 minutes.
- Cooling is not approved below 55 °F outdoor without a low-ambient kit, hence the cooling lockout.
- Low 24 V fault below 18 VAC: keep the thermostat's power draw small (the Dial with its converter is well under 2 W).

## External references

- ClimateTalk CT-485 spec documents and web API notes: https://github.com/rrmayer/climate-talk-web-api
  (protocol framing, message types, MDI layouts — the most complete public spec collection)
- ClimateTalk Python implementation: https://github.com/kdschlosser/ClimateTalk
  (per-device MDI decoders under `climatetalk/mdi/`; the gas furnace status layout in
  `components/comfortnet/comfortnet_monitor.h` follows `mdi/furnace.py` and was confirmed
  against live captures from this bus)
- Net485 Arduino implementation: https://github.com/kpishere/Net485
- esphome-econet (similar ESPHome bus-monitor architecture): https://github.com/esphome-econet
