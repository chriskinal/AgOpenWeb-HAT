<!-- SPDX-License-Identifier: CERN-OHL-P-2.0 -->
<!-- Copyright (c) 2026 The AgOpenWeb-HAT contributors -->

# AgOpenWeb HAT — Issues and Checks

> Open decisions, checks still to do, and results so far.
>
> **Part of the HAT document set:**
> - `HARDWARE_HAT_DESIGN.md`: why
> - `HARDWARE_HAT_NETLIST.md`: wiring
> - `HARDWARE_HAT_BOM.md`: parts
> - this file: open items
>
> Ref designators match across all four.
>
> IDs: **H#** = a design decision or open item; **B#** = a bench check.
> Status: **open**, **decided**, **pass**, **fail**.

## 1. Open decisions and items

| ID | Item | Proposal | Status |
|---|---|---|---|
| **H1** | Vehicle power path | ~~J4 on the HAT, switched through Q2 to the IO board~~ → **12 V straight to the IO board's J20**. The HAT switches only its own 5 V (Q2) and holds the CM4 off via `GLOBAL_EN` (Q1). J4, J5 and the reverse-polarity stage removed; J3.1 becomes a 12 V sense wire. | **decided 2026-09-25:** direct power (design §4) |
| **H2** | CAN transceiver current | The 5 V budget assumes ~70 mA per MCP251863 transceiver when dominant (design §4.7). Check the datasheet figure. | open |
| **H3** | GNSS board dimensions | Measure on real boards: the EMAX's square hole pattern (36.0 × 36.0 on H5/H9/H10; its odd fourth hole is unused) and its left-edge connector; the UM982EB's antenna-end hole spacing (34.3 mm in the part, matching v5.0; another footprint says 34.0) and the distance from those holes to its header (64.6 mm). With Ø 3.3 holes and M3 screws there's only ~±0.15 mm of play. | **UM982EB side closed 2026-10-10:** a UM982EB fitted on J7 and standoffs H5/H6, holes lined up well. **EMAX UM981 side closed 2026-10-10:** fitted on J6 and its standoffs, holes line up. Both GNSS footprints are verified against real boards |
| **H4** | GNSS UART logic level | Confirm both boards' TX1/RX1 are 3.3 V, not shifted to 5 V. | **UM982EB works 2026-10-10** on UART5 at 3.3 V logic, both directions (sentences in, commands answered). **EMAX UM981 works 2026-10-10** on the same UART. Neither board's TX level was metered, only seen to work |
| **H6** | NVMe standby draw | The 150 µA IO-board figure (B13) — check whether an NVMe in the PCIe slot adds to it; the slot's 3.3 V converter runs from 12 V. | **Answered 2026-10-19: yes, about 80 mA** with the key off and the CM4 shut down (dev unit with its NVMe, Samsung MZ9L4128HCHQ), against under 1 mA booting from an SD card with no NVMe (B7). The slot's supply stays on from the IO board's 12 V whatever the latch does. 80 mA flattens a 100 Ah battery in about 50 days: a tractor parked for a winter. Noted in design §4.5 as a fact, not a recommendation (2026-10-19) |
| **H5** | LCSC stock and fees | Re-check stock at order time (the 2026-09-23 figures are a snapshot), especially J7 (C22436146, ~1.1k). Confirm whether "Pref-Ext" parts carry the extended fee. | open |
| **H7** | `SW_REMOTE` on GPIO2 can't go low | GPIO2 (J1.3) has a 1.8 kΩ pull-up on the CM4. With R30 at 1 kΩ, a closed switch gives ~1.3 V, not a valid low. Move `SW_REMOTE` to another GPIO and put a driven signal on GPIO2 (a CAN interrupt or `MOT_DIR`). | **decided 2026-09-27:** `SW_REMOTE` moved to GPIO22, `MOT_DIR` on GPIO2 (H8) |
| **H8** | GPIO swap for routing | Switches on pins 11/13/15, `CAN2_INT`/`CAN3_INT` on pins 35/38, `MOT_DIR` on pin 3, `PIEZO_PWM` on pin 16, `WDT_WDI` on pin 31. Cuts ratsnest crossings from 446 to 350 (with H11) and fixes H7. Needs schematic, software pin map and doc changes. | **decided 2026-09-27:** adopted (design §7); schematic and PCB to follow |
| **H9** | D2 / D5 leakage | The B5819W Schottky clamps leak when hot and can lift `KEY_SENSE` toward the 0.61 V key-on threshold. The dividers never exceed ~3 V, so leave D2/D5 unfitted or fit 1N4148W (C81598). | **decided 2026-09-28:** 1N4148W (C81598) on the existing SOD-123 footprint; no PCB change |
| **H10** | J1.17 on `CM4_3V3` | J1.1 and J1.17 are the same rail on the IO board. Drop J1.17 from the net to save a route. | **decided 2026-09-28:** J1.17 left unconnected; `CM4_3V3` comes in on J1.1 only |
| **H11** | Placement moves for routing | U7 block to X 38–50, Y −28…−38; X1 block into U7's old spot; U4 block to X 43–48, Y −55…−65; U11 below J1 beside R39; SW1 beside U10; R27 beside C33. Keep X 33–38 below J1 clear. Checked for overlaps and net length only, not routed. Scripts: `hardware/tools/hat-audit/`. | **done 2026-09-27:** moves made; routing improved |
| **H12** | Routing rules | The 2026-09-26 PCB has no GND pour and uses 0.125 mm tracks / 0.10 mm clearance everywhere, power included; 23 of 98 nets are incomplete. Pour GND on the bottom layer, use 0.2 / 0.2 mm with 0.5 mm power, and hand-route power, SPI, CAN pairs and clock first. Consider 4 layers. | **done 2026-09-28:** 4 layers (Inner1 GND plane, Inner2 signal + GND pour), 0.2 / 0.2 mm, 0.5 mm power; all nets routed |
| **H13** | J3 and H10 positions | On the PCB J3 pin 1 is at X 3.93 (design §2: 4.63) and H10 is at Y −40.0 (design §2: −39.5). Confirm which is intended. | **H10 closed 2026-11-25:** the PCB is right (Y −40.00, Ø 3.3, as §2.2 and the BOM already had; the EMAX fits on it, H3); design §2's editor table corrected. **J3 closed 2026-11-25:** the PCB is right too (centre X 5.20, pin 1 X 3.93, body X 0.65–9.77, as on the built boards); design §2 and §8.1 corrected |
| **H14** | WAS / current-sense input protection | D13/D14 (ESD9B5V) sit before R26/R27, so a 12 V short on J3.4 or J3.6 would destroy them. Accept, or note it in the harness doc. | open |
| **H15** | A UM982EB died on the bench, 2026-10-10 | The receiver on J7 (serial ending LR23A4231717302) worked at 20:52 and sent nothing from the power cycle at 20:57 on; ERR and RST lit, the same on another carrier board. In that window CAN2 and CAN3 were being linked at J3 by hand, first crossed, with power on. A second UM982 then ran normally on the same socket, so `5V_MAIN`, GND, `GPS_TX` and `GPS_RX` are good and the HAT took no damage. That unit (serial ending LR21B2223411610, firmware R4.10 Build 11826) is now the dev unit's receiver: on 2026-10-11 its COM1 went from 921600 to 460800 and was saved, and its other settings were corrected from the GPS page (heading had been variable length; fixed length is right for two antennas on one roof); RTK fix with corrections through the daemon. Cause not established. The CAN link alone has no path to the receiver. Candidates: the receiver lifted or refitted with power on, or seated a row out; or a link wire touching J3.21 (`KEY_IN`, 12 V), which is next to J3.19 (`CAN3_H`). To decide: whether J3.21 beside a signal pin deserves a note in the harness section, and a rule that the unit is powered off before the receiver or J3 is touched. | open |
| **H16** | Status LEDs face the wrong way (first order) | D19–D22 (SK6812SIDE-A) were laid out rotated 180° from the intended direction, so on the two boards of the first order (2026-10-09) they face away from where they were meant to. They work: cosmetic, not functional. | **fixed in the PCB file 2026-10-31**; the two first-order boards keep it. The only erratum on those boards. The corrected export (`PCB_PCB_AOW-HAT-Ready-For-Order_2026-10-31`) was audited against the ordered one: D19–D22 turned 180° (D21 also 0.1 mm), C47–C49 moved 1.1 mm inward, the LED chain re-routed (6 more vias); no other part moved and no pad changed net. All 98 nets routed (`conn.py`), EasyEDA DRC clean once the Inner2 GND pour was rebuilt (it had kept its old fill over the four new vias) |
| **H17** | J2 on a Pi 4B host | On a Pi 4B the HAT's J2 socket doesn't mate. The Pi's J2 has the same pinout, in the same order (pin 1 `GLOBAL_EN` at the +x end, 2 GND, 3 `RUN`); Raspberry Pi's Pi 4B mechanical drawing puts its centre 12.0 mm from the left edge and 20.5 mm from the bottom: HAT (12.0, 35.5), 3.5 mm left of and 3.5 mm below the HAT's J2 centre (15.5, 32.0). A second footprint there doesn't fit: through-hole pads (editor X 9.46 / 12.0 / 14.54, Y −51.5) land in J3's body, on D6 and by R23/R24 and a CAN1_L via; an SMD socket on the bottom misses those, but the 8.5 mm SMD sockets have staggered legs and one pad hits J2's pads whichever way it faces (tried in EasyEDA, 2026-11-05), and no in-line 8.5 mm SMD socket was found. | **decided 2026-11-25:** a second layout for the Pi 4B (design §1 "Host", §2.1). J2 there is a 5 mm SMD 1 × 3 socket on the bottom (C42379196) centred at editor (12.00, −51.50), pin 1 at +X, with no IO-board J2 pads to clash with; a long-pin male header in the Pi's J2 mates with it. Audited clean 2026-11-25 (98/98 nets, bottom clearance ≥ 0.235 mm). Not yet built. (2026-11-05: wired pin 1 to pin 1 on the IO layout for the bench unit.) |
| **H18** | No pull-down on `STEER_EN` | `STEER_EN` (J1.18) runs through R36 330 Ω to `STEER_EN_OUT` (J3.12) with no resistor to GND on the HAT. Steering is off at boot only because the host's GPIO24 has a default pull-down (BCM2711, ~50 k). Nothing holds J3.12 low while the host is off, held off by Q1, or halted, or on a host whose pin has another default: on 2026-11-22 the Orange Pi 4 Pro's pin 18 turned out to be PK25 (a plain GPIO), behind 100 Ω, default unknown. `STEER_EN` low is the safe state, so it shouldn't depend on the host. Add 10 k from `STEER_EN_OUT` to GND, on the J3 side of R36 so it also holds with the host unpowered: 0.33 mA when enabled, low enough to win over a driver's input leakage or a weak pull-up. Bench check: J3.12 stays below 0.4 V through boot, with the CM4 held off, and after a halt. | **decided 2026-11-25:** add it to both layouts (IO board and Pi 4B) in the next revision: **R43** 10 k 0402 (C25744), `STEER_EN_OUT` to GND, in the netlist, BOM and design doc (§6 steering outputs) since 2026-11-25; to be drawn in the schematic |
| **H19** | Hold from `RUN` (J2.3), not `CM4_3V3` (J1.1) | The hold (design §4.4 block C: R9 → D4 → C8/R10 → `HOLD_G` → Q4) is fed from J1.1, the 3.3 V on the 40-pin header, on the assumption that it falls at halt. It does on the CM4 IO Board (B1) and the Pi 4B. On Waveshare's CM4-NANO-A and NANO-B carriers, header pins 1 and 17 come from the carrier's own regulator and stay up at halt. The latch never lets go: after a key-off shutdown the unit stays powered, and the next key on doesn't boot it. The bench workaround on a NANO-A: pull the carrier's header pin 1 and wire its H2 pad (`CM4_3V3`) to J1.1. `RUN` is the host's own running signal on every host the HAT fits. On a Pi 4B it was measured high while running and 0 V halted (2026-12-14), and the IO board's `RUN_PG` is 0 V halted (B1). Proposal: feed R9 from J2.3 (net `RUN_PG`, already there for the watchdog through R38) instead of J1.1. Raise R9 from 1 k to about 100 k, so charging C8 at boot can't load `RUN` (about 30 µA instead of 3 mA). The watchdog's ~210 ms reset pulse on `RUN` is still bridged by the 1.2–2.6 s decay. The low-voltage cut-off still latches: Q1 holds `GLOBAL_EN` low, so `RUN` stays low. Both layouts. A NANO carrier still needs a wire or adapter to its J2-equivalent: the NANO-A's H4 is reversed (pin 1 `RUN`, pin 3 `GLOBAL_EN`), and the NANO-B's order is unverified. Checks: B21–B24. | **proposed 2026-12-14**, pending B21–B24 |

## 2. Bench checks

### 2.1 Done: CM4 IO Board, Raspberry Pi OS, bootloader 2023-01-11 (`8ba17717`), 2026-09-23

| ID | Check | Result |
|---|---|---|
| **B1** | `CM4_3V3` (40-pin header pin 1) falls at halt with `POWER_OFF_ON_HALT=1`, `WAKE_ON_GPIO=0` | **pass.** Drops to 0 V. With the stock `POWER_OFF_ON_HALT=0` it stays up, so the EEPROM setting is required. The IO board schematic also shows `RUN_PG` at 0 V while halted. |
| **B2** | `CM4_3V3` doesn't dip across `sudo reboot` or a `RUN_PG` reset | **pass.** No dip on reboot, or on a ~0.2 s tap of the IO board's J1 pad 3 (`RUN_PG`) to pad 2, which simulates U10's ~210 ms pulse. The 1.2–2.6 s hold is pure margin. |
| **B13** | IO board current at 12 V with the CM4 halted (`POWER_OFF_ON_HALT=1`) | **pass (2026-09-25): ~150 µA**, which made direct power viable (H1). NVMe fitted? See H6. |
| **B3** | A `GLOBAL_EN` pulse restarts a halted CM4 with 5 V still on | **pass.** A short tap and a multi-second hold (it boots on release) both work. Done through the IO board's J2 pins 13–14, its own wake button, which pulls `GLOBAL_EN` to `RUN_PG` (0 V while halted). |

Setup note: writing the EEPROM from Linux on a CM4 needs a `[cm4]` block in `config.txt`, and on
this bench that lost the saved Wi-Fi profile. Use `rpiboot` instead (design §7).

### 2.1a Done: assembled HAT alone on the bench, 2026-10-10

Boards from JLCPCB, assembled, J1/J2 sockets fitted. Bench supplies only: 5 V on J1.2 (`5V_IO`),
12 V on J3.21 (key) and J3.1 (sense), a 100 kΩ from J2.1 to `3V3_AON` standing in for the CM4's
`GLOBAL_EN` pull-up, a jumper from `3V3_AON` to J1.1 standing in for a running CM4.

| ID | Check | Result |
|---|---|---|
| **B16** | No shorts on `5V_IO`, `5V_MAIN`, `+3V3`, `3V3_AON`; D6–D8 alike in diode test; CAN pairs open; R9/D4 path intact | **pass.** Video-microscope inspection clean. (A lead slipped near J3.21/J2 during setup, no damage found.) |
| **B17** | Latch off with the key off: `5V_MAIN` 0 V, Q1 holds J2.1 low | **pass.** |
| **B18** | Key on: `5V_MAIN` and `+3V3` up, J2.1 released; key off: `5V_MAIN` drops at once | **pass.** |
| **B19** | Hold path: `CM4_3V3` jumpered → latch on; hold of 1.2–2.6 s after it is removed | **pass.** |
| **B20** | Low-voltage comparator: U3.1 low at 12 V on J3.1, high about 1 s after dropping to 11.0 V | **pass.** |

### 2.2 To do before trusting it in a tractor

| ID | Check | Why | Status |
|---|---|---|---|
| **B4** | **Crank dip on the IO board:** run the IO board + HAT from a bench supply stepped down to 8, 7, 6 V for 1–5 s | the IO board is **rated down to 7.5 V**; a hard crank may reset it | open |
| **B5** | **Meter the IO board's J20** before building the J5 lead: pin 1 should read +12 V (barrel jack powered) | J20's pin order is the reverse of floppy-cable colours | open |
| **B6** | **Latch off-state:** key off, CM4 halted → `5V_MAIN` at 0 V and `GLOBAL_EN` held low (the CM4 stays off) | | **pass (2026-10-10):** on the IO board with the CM4 running Trixie and `aow-keymon`, taking 12 V off J3.21 gave an orderly shutdown and the unit went off. (With J3.1 unconnected the low-voltage cut-off had cut it hard ~10 s after key-off: the sense wire must be connected.) `5V_MAIN` 0.1 V and `CM4_3V3` 0.001 V after the halt (B15) |
| **B7** | **Standby draw** of the whole system with the key off, compared with the ≈ 0.31 mA estimate (design §4.5) | | **pass (2026-10-19): under 1 mA** at 12 V, the dev unit booting from an 8 GB SD card (fresh Trixie Lite, RT kernel, `aow-hatd` 0.2.20, AgOpenWeb), no NVMe, HAT and UM982EB fitted. Key off gave an orderly shutdown, key on restarted it. The exact figure below 1 mA was not read off. With the NVMe fitted it was about 80 mA (H6) |
| **B14** | **Battery connect with the key off:** the CM4 must not boot (Q1 holds `GLOBAL_EN` low from power-up). If it does start briefly, it should shut itself down | power-up race between the IO board's 5 V and Q1 | **pass (2026-10-10):** 12 V reconnected at J20 with the key off: the CM4 stays off. Key on (12 V on J3.21) boots it, from the held-off state and after a key-off shutdown. The watchdog reset (RUN_PG) reboots it with the key on |
| **B8** | **Low-voltage cut-off:** trips at 11.5 V ± 0.2 V, only 6–13 s after key-off | | open, needs the built HAT |
| **B9** | **Restart:** key off → on during shutdown, and a UI shutdown with the key on, both restart the CM4 | block E | **pass (2026-10-10)** for the UI-shutdown case: `systemctl poweroff` with the key on, the CM4 halted and restarted by itself, back on SSH 48 s after the command with 19 s of uptime. Key off → on during shutdown not yet tried (same block E path) |
| **B21** | **`RUN` on each host (H19):** meter J2.3 running, across `sudo reboot`, during a watchdog reset, and halted. Do it on the Pi 4B, the CM4 IO Board and a CM4-NANO-B. Expected: high while running, 0 V halted, and only the ~210 ms dip on a watchdog reset | that `RUN` means "running" on every host | Pi 4B running and halted **pass (2026-12-14)**; the rest open |
| **B22** | **Hold from `RUN` (H19):** R9 lifted from J1.1, wired from J2.3 through 100 k. Expected: `HOLD_G` ≥ the old ~2.6 V less ~0.1 V while running, and Q4 stays on | R9's drop at 100 k | open |
| **B23** | **Reboot and watchdog with the hold from `RUN`:** `sudo reboot` and `aow-hatd --test-hang-after` with the key off (the hold alone keeps it on). Expected: the unit reboots and stays powered | the dips are bridged | open |
| **B24** | **Key-off shutdown with the hold from `RUN`**, on the Pi 4B and the NANO-B. Expected: the latch releases after halt (`5V_MAIN` 0 V), key on boots it again, and B9's restart still works | the NANO fix itself | open |
| **B10** | **Crank test on a machine** with the keyed feed on IGN/RUN: no dropouts, no false trips | | open |
| **B11** | **Shutdown time** on the production image (key-off → halt) | the key monitor and the UI should know it | open |
| **B12** | **5 V current** on the built system (the CM4 busy, CAN traffic, GNSS running) against the ≈ 1.6 A typical / 2.77 A worst estimate | | open |
| **B15** | **Back-powering at halt:** with the HAT fitted and the key off, `CM4_3V3` falls to 0 V after halt and the latch releases | U9 and the CAN chips still drive high into the unpowered CM4 pins, which may hold `CM4_3V3` and `HOLD_G` up | **pass (2026-10-10):** after a key-off shutdown, J1.1 `CM4_3V3` = 0.001 V, J3.3 `5V_MAIN` = 0.1 V. No back-powering; the latch releases |
