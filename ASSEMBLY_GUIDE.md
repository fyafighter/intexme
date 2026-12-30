# ESP32 controller for the Intex PureSpa Plus: hardware assembly guide

For: Intex 28431EP PureSpa Plus with the SB-H20 wired control panel
Written: 2026-12-30. Based on published builds and datasheets (see [Sources](#sources)). This exact assembly has not been built or tested by the author, so the meter checks in section C are required, not optional.

## Read this first: five things to know before you buy or solder

1. **The spa's own plug is probably not JST-XH.** Published photos and pinouts of the SB-H20 show a round, threaded, keyed Intex plug with 5 contacts (three in one row, two in the other). A JST-XH harness will not mate with it. JST-XH is also not waterproof, and its pitch is 2.50 mm, not 2.54 mm (close enough for a 5-pin header in perfboard). **Unplug the spa and look at your panel cable before ordering.**
   - If yours is the round plug, you can still avoid cutting: 3D-printed mating connectors exist ([Printables 509289](https://www.printables.com/en/model/509289-intex-purespa-whirlpool-controller-electromechanic), [Thingiverse 4130911](https://www.thingiverse.com/thing:4130911)). Use them for the two spa ends of the Y, and use JST-XH only for J1 inside the box.
   - The wiring below is the same either way.
2. **This is a parallel tap, not a true man-in-the-middle.** The factory panel stays directly wired to the pump base and the ESP32 listens alongside it. That is enough to read the panel state and to send button presses, and it is how the published builds work. It cannot block or change what the panel sends.
3. **It can only press buttons.** It cannot restore power after a GFCI trip, because the ESP32 loses power too. A fault such as E90 or E96 needs the cause fixed and the spa unplugged. Firmware should never press Power to get past an E-code.
4. **The spare current on the spa's 5V rail is unknown.** A published ESP32 build on a 28431E measured about 66 mA steady and 110 to 120 mA peaks, at reduced Wi-Fi power. The ESP32 can draw about 240 mA at full Wi-Fi power, and Espressif asks for a supply that can deliver 500 mA. Limit Wi-Fi transmit power in firmware (that build used 12 dBm) and do check C5.
5. **The 470 Ω resistors do not make USB safe.** They limit current if the ESP32 and the spa ever drive a line against each other. They are not what stops back-powering here: the BSS138 channels already block that while the ESP32 is off, and GPIO19, 22 and 23 are not boot-strapping pins. Keep them, since they cost nothing and do not slow this bus noticeably, but still obey the USB rule in section D.

## Parts

| Ref | Part | Notes |
|---|---|---|
| U1 | ESP32-DevKitC, 38-pin or 30-pin | WROOM or WROVER. GPIO19, 22 and 23 are free on both |
| U2 | 4-channel BSS138 level shifter | HV = 5V, LV = 3.3V. Do not substitute a TXS0108E |
| R1, R2, R3 | 470 Ω, 1/4 W | CLK, DATA, LATCH |
| F1 | 5x20 mm inline holder + 500 mA fast-blow glass fuse | In the +5V lead, within about 10 cm of the Y |
| Y1 | 5-wire Y pass-through harness | See point 1 for the spa-end connectors |
| J1 | 5-pin JST-XH header and plug | Board connector inside the box |
| | Perfboard, 26 x 31 holes or larger (about 70 x 90 mm) | Plated through holes hold up better to vibration |
| | Two female header strips (2 x 19 or 2 x 15) | Socket for U1 |
| | IP65 junction box, plastic, with cable gland | Metal would block Wi-Fi |
| | 24 AWG stranded wire, 4 nylon standoffs, zip ties, heat shrink | |
| C1 (optional) | 10 µF, 16 V or higher capacitor | My addition. Published builds fit one across 5V and GND to smooth Wi-Fi peaks |

**About F1:** 500 mA is your specification and it will protect the wiring from a hard short. It may not protect the spa's supply, whose limit could be lower than the fuse. Two published builds use smaller slow-blow fuses (200 mA and 250 mA). If check C5 shows a normal draw, 250 mA slow-blow is the more protective choice and fits the same holder.

## A. Wiring diagram

```text
  PUMP BASE                                                      CONTROL PANEL
  (factory plug)            Y1: all 5 wires pass straight through (factory plug)
 +------------+                                                +--------------+
 | +5V        |=====*==========================================| +5V          |
 | GND        |=====|=====*====================================| GND          |
 | CLK        |=====|=====|=====*==============================| CLK          |
 | DATA       |=====|=====|=====|=====*========================| DATA         |
 | LATCH      |=====|=====|=====|=====|=====*==================| LATCH        |
 +------------+     |     |     |     |     |                  +--------------+
                    |     |     |     |     |
                  [F1]    |     |     |     |      * = tap joint (Y branch)
                  500mA   |     |     |     |
                  fast    |     |     |     |
                    |     |     |     |     |
              +-----+-----+-----+-----+-----+-----+
           J1 |    1:5V 2:GND 3:CLK 4:DAT 5:LAT    |   JST-XH, inside the box
              +-----+-----+-----+-----+-----+-----+
                    |     |     |     |     |
                    A     B     C     D     E       (continues below)


                       U2: BSS138 SHIFTER                     U1: ESP32-DevKitC
                      HV side      LV side                   +------------------+
                    +-----------+-----------+                |                  |
  A (+5V fused) -*--| HV        |        LV |----------------| 3V3 (output)     |
                 |  |           |           |                |                  |
  B (GND) ----*--|--| GND       |       GND |--*-------------| GND              |
              |  |  |           |           |  |             |                  |
  C (CLK) ----|--|--| HV1  <->  |       LV1 |--|--[R1 470]---| GPIO19           |
  D (DATA) ---|--|--| HV2  <->  |       LV2 |--|--[R2 470]---| GPIO22           |
  E (LATCH) --|--|--| HV3  <->  |       LV3 |--|--[R3 470]---| GPIO23           |
              |  |  | HV4  n/c  |  n/c  LV4 |  |             |                  |
              |  |  +-----------+-----------+  |             |                  |
              |  |                             |             |                  |
              +--|-----------------------------+             |                  |
                 |                                           |                  |
                 +-------------------------------------------| 5V (VIN)         |
                                                             |                  |
                                                             | USB: NOTHING     |
                                                             | PLUGGED IN       |
                                                             +------------------+
```

Lines cross without joining unless marked `*`. The two GND pins on U2 and the ESP32 GND are all one net.

| Net | From | Through | To |
|---|---|---|---|
| +5V | Spa +5V | F1, J1-1 | ESP32 5V (VIN) **and** U2 HV |
| 3.3V | ESP32 3V3 | | U2 LV only |
| GND | Spa GND | J1-2 | ESP32 GND **and** both U2 GND pins |
| CLK | Spa CLK | J1-3, HV1 to LV1, R1 | GPIO19 |
| DATA | Spa DATA | J1-4, HV2 to LV2, R2 | GPIO22 |
| LATCH | Spa LATCH | J1-5, HV3 to LV3, R3 | GPIO23 |

### Finding the spa wires

**Do not trust wire colors.** Two published sources agree on the round plug's contact positions, but a 28431E owner found white and yellow swapped compared with one of them. Use the meter (check C4) to decide.

| Round plug contact | Function | Colors reported |
|---|---|---|
| 1 | +5V | red |
| 2 | GND | green |
| 3 | DATA | white or yellow |
| 4 | CLK | yellow or white |
| 5 | LATCH | black |

```text
 Round Intex plug (male), as numbered in the jnsbyr schematic, key at the top:

              [key]
         1      2      3
            5      4
```

The socket is a mirror image. This contact numbering is **not** the J1 numbering used in this guide.

If CLK and DATA end up swapped, nothing is damaged. Firmware that auto-detects the clock (the nalditopr ESP32 component) handles it. Other firmware needs the two pin numbers swapped.

## B. Perfboard layout and soldering

View is from the **top (component) side**. Holes are written as column then row, so `C13 R12` is column 13, row 12. Your ESP32 sits with its antenna at the top and USB at the bottom.

```text
                        1 1 1 1 1 1 1 1 1 1 2 2 2 2 2 2 2
      1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6
R1    O . . . . . . . . . . . . . . . . . . . . . . . . O
R2    . . . . . . . . . . . . . . . . . . . . . . . . . .   antenna end: keep rows 1-4 clear of wire and metal
R3    . . . . . . . . . . . . . . . . . . . . . . . . . .
R4    . . . . . . . . . . . . . . . . . . . . . . . . . .
R5    . . 3 . . . . . . . . . G . . . . . . . . . . . . .
R6    . . E . . . . . . . . . C . . . . . . . . . . . . .   C = GPIO23
R7    . . E . . . . . . . . . B . r = = = r L . . . H . .   B = GPIO22   R1, LV1/HV1
R8    . . E . . . . . . . . . E . r = = = r L . . . H . .   R2, LV2/HV2
R9    . . E . . . . . . . . . E . . . . . . L . . . H . .   LV/HV supply pins
R10   . . E . . . . . . . . . E . . . . . . L . . . H . .   module GND pins
R11   . . E . . . . . . . . . G . r = = = r L . . . H . .   R3, LV3/HV3
R12   . . E . . . . . . . . . A . . . . . . L . . . H . .   A = GPIO19   LV4/HV4 unused
R13   . . E . . . . . . . . . E . . . . . . . . . . . . .
R14   . . E . . . . . . . . . E . . . . . . . . . . . . .
R15   . . E . . . . . . . . . E . . . . . . . . . . . . .
R16   . . E . . . . . . . . . E . . . . . . . . . . . . .
R17   . . E . . . . . . . . . E . . . . . . . . . . . . .
R18   . . G . . . . . . . . . E . . . . . . . . . . . . .
R19   . . E . . . . . . . . . E . . . . . . . . . . . . .
R20   . . E . . . . . . . . . E . . . . . . . . . . . . .
R21   . . E . . . . . . . . . E . . . . . . . . . . . . .
R22   . . E . . . . . . . . . E . . . . . . . . . . . . .
R23   . . 5 . . . . . . . . . E . . . . . . . . . . . . .   5 = ESP32 5V pin, USB end
R24   . . . . . . . . . . . . . . . . . . . . . . . . . .
R25   . . + + + + + c + + + + + + + + + + + + + + + + + .   +5V bus (solder side)
R26   . . . . . . . . . . . . . . . . . . . . . . . . . .
R27   . . - - - - - c - - - - - - - - - - - - - - - - - .   GND bus (solder side)
R28   . . . . . . . . . . . . . . . . . . . . . . . . . .
R29   . . . . . . . . . . . . . . . . . 1 2 3 4 5 . . . .   J1 pins 1 to 5
R30   . . . . . . . . . . . . . . . . . . . . . . . . . .
R31   O . . . . . . . . . . . . . . . . . . . . . . . . O
```

`E` other ESP32 socket pins, `3` = 3V3, `5` = 5V, `G` = GND, `L`/`H` = level shifter LV/HV pins, `r===r` = resistor, `c` = optional C1, `+`/`-` = bus wires, `O` = mounting holes.

### Where each part goes

| Part | Position |
|---|---|
| U1 socket, left strip | C3, from R5 down |
| U1 socket, right strip | C13, from R5 down |
| U2, LV row | C20, R7 to R12: LV1, LV2, LV, GND, LV3, LV4 |
| U2, HV row | C24, R7 to R12: HV1, HV2, HV, GND, HV3, HV4 |
| R1 (CLK) | R7, C15 to C19 |
| R2 (DATA) | R8, C15 to C19 |
| R3 (LATCH) | R11, C15 to C19 |
| +5V bus | R25, solder side |
| GND bus | R27, solder side |
| J1 | R29, C18 to C22: 5V, GND, CLK, DATA, LATCH |
| C1 (optional) | C8, R25 (+) to R27 (-) |

**Measure before you solder.** The map assumes ESP32 pin rows 10 holes apart (25.4 mm) and shifter rows 4 holes apart (10.16 mm). Some 30-pin boards and shifter clones are narrower or wider. If yours differs, move the left ESP32 strip or the HV column and keep everything else. Also check that your shifter's printed labels run in the order above, because clones vary. **Follow the printed labels, not the position.**

### ESP32 pin positions, counted from the antenna end

| Signal | 38-pin DevKitC V4 | Common 30-pin board (check your labels) |
|---|---|---|
| GPIO23 | right strip, pin 2 (C13 R6) | right strip, pin 1 (C13 R5) |
| GPIO22 | right strip, pin 3 (C13 R7) | right strip, pin 2 (C13 R6) |
| GPIO19 | right strip, pin 8 (C13 R12) | right strip, pin 6 (C13 R10) |
| 3V3 | left strip, pin 1 (C3 R5) | right strip, pin 15 (C13 R19) |
| 5V / VIN | left strip, pin 19 (C3 R23) | left strip, pin 15 (C3 R19) |
| GND | left strip, pin 14 (C3 R18) | left strip, pin 14 (C3 R18) |

The grid shows the 38-pin board. On it, the pin next to 5V is `CMD`, which belongs to the flash chip. A solder bridge there will stop the board from booting.

### Soldering order

1. **Dry-fit everything** in the box, including the USB end, the cable gland and the lid.
2. **ESP32 socket.** Push the two female strips onto the ESP32 pins, set the assembly in the board, and solder one pin at each end of each strip. Check it is flat, solder the rest, then **remove the ESP32**. It stays out until check C5.
3. **Level shifter.** Solder its male headers straight into the perfboard with no socket. Tack two opposite corners, check it is flat, then finish.
4. **Resistors.** Lay them flat against the board. Bend the C19 leg on the solder side to its LV pin at C20: R1 to LV1, R2 to LV2, R3 to LV3. Leave column 14 empty.
5. **GPIO wires.** On the solder side, run insulated wire from each C15 leg to its ESP32 socket pin: R1 to GPIO19, R2 to GPIO22, R3 to GPIO23. On the 38-pin board R1 sits beside GPIO22 and R2 beside TX, which they do **not** connect to, so label the wires first.
6. **Buses.** Lay bare tinned wire along R25 (+5V) and R27 (GND), soldering every third hole.
7. **Power wires (insulated).**
   - J1-1 to the +5V bus. +5V bus to ESP32 5V, and +5V bus to U2 HV.
   - J1-2 to the GND bus. GND bus to ESP32 GND, U2 GND on the HV side, and U2 GND on the LV side.
   - ESP32 3V3 to U2 LV. **This wire never touches the +5V bus.**
8. **Signal wires (insulated, top side).** J1-3 to HV1, J1-4 to HV2, J1-5 to HV3. Land them at column 25 and bridge to column 24.
9. **C1 if used.** Positive leg to R25. A polarized capacitor fitted backwards can burst.
10. **Harness lead.** Fit F1 in the +5V wire close to the Y joint. Crimp the J1 plug. Slide heat shrink over every joint, and stagger the joints so neighbors cannot touch.
11. **Clean and inspect** under bright light. Look for bridges around C13, C20 and C24. Do not coat anything until all the checks pass.

### Making it survive vibration

- **Do not mount the box on the pump or blower housing.** Fix it to a wall, post or stand and let the cable take up the movement.
- Strap the ESP32 into its socket with a zip tie around the board and perfboard, across the middle. Keep it off the antenna and the buttons.
- Use stranded wire. Leave a small slack loop at each end and secure each wire within about 15 mm of its joint with neutral-cure silicone.
- Mount the board on four nylon standoffs with locking nuts, or with thread locker that is safe for nylon.
- Clamp the harness in the gland and add a zip tie just inside, so a tug never reaches J1.
- Enter the box **from below**, with a drip loop in the cable. Add a desiccant pack.
- Once everything passes, brush conformal coating on the solder side. Mask J1, the ESP32 socket and the USB port.

## C. Multimeter checks before power-on

Work in order. **Stop at any failed line** and fix it before going on. Unplug the spa from the wall every time you connect or disconnect anything.

### C1. Bare board: no spa, no ESP32, no harness

| Done | Meter mode | Probe between | Pass |
|---|---|---|---|
| [ ] | Continuity | +5V bus and GND bus | No steady beep. With C1 fitted, a brief chirp is normal |
| [ ] | Continuity | +5V bus and ESP32 3V3 socket | No beep |
| [ ] | Continuity | ESP32 3V3 socket and GND bus | No beep |
| [ ] | Continuity | J1-1 to ESP32 5V socket, and to U2 HV | Beep on both |
| [ ] | Continuity | J1-2 to ESP32 GND socket, and to both U2 GND pins | Beep on all three |
| [ ] | Continuity | ESP32 3V3 socket to U2 LV | Beep |
| [ ] | Continuity | J1-3 to HV1, J1-4 to HV2, J1-5 to HV3 | Beep on each |
| [ ] | Ohms | LV1 to GPIO19 socket | 447 to 494 Ω |
| [ ] | Ohms | LV2 to GPIO22 socket | 447 to 494 Ω |
| [ ] | Ohms | LV3 to GPIO23 socket | 447 to 494 Ω |
| [ ] | Ohms | HV1, HV2, HV3 each to U2 HV | About 10 kΩ (the module's pull-ups) |
| [ ] | Ohms | LV1, LV2, LV3 each to U2 LV | About 10 kΩ |
| [ ] | Continuity | Each GPIO socket pin to the pin on either side of it | No beep |

The 447 to 494 Ω range is 470 Ω ±5%. In-circuit readings can shift slightly with probe direction.

### C2. Harness and fuse: disconnected from everything

| Done | Meter mode | Probe between | Pass |
|---|---|---|---|
| [ ] | Ohms | F1, out of its holder | Under about 2 Ω |
| [ ] | Continuity | Each contact, pump-base end to the **same** contact at the panel end | Beep, 5 of 5 |
| [ ] | Continuity | Each spa contact to its J1 plug contact (fuse fitted) | Beep, 5 of 5, in the J1 order |
| [ ] | Continuity | Every contact to every other contact | No beep, all 10 pairs |
| [ ] | Continuity | Remove F1, then spa +5V to J1-1 | No beep, which proves the fuse is in the +5V lead |

### C3. Isolation from the 120V side

With the spa **unplugged from the wall**, measure ohms from the harness GND and +5V to each flat blade of the spa's power plug. Pass is over 20 MΩ or "OL" on all four readings.

**This test has a limit.** The GFCI in the plug may disconnect the blades when it has no power, so "OL" does not prove isolation. A reading below 20 MΩ is a definite fail. A multimeter cannot certify mains isolation, so if you have any doubt, ask an electrician for an insulation test. Do not open the pump base to investigate.

### C4. Live harness: J1 plug not connected to the board

1. With the spa unplugged, fit the Y between pump base and panel. **Remove F1.** Keep the loose J1 plug dry and insulated.
2. Put on dry shoes, keep both hands clear of the tub, and have nobody in the water. Plug in the spa and test its GFCI.
3. Black probe on GND, DC volts. One slip between neighboring contacts can damage the spa, so probe one contact at a time.

| Done | Point | Expected (yours) | Pass |
|---|---|---|---|
| [ ] | +5V, on the spa side of F1's holder | Steady 5.0 V | 4.75 to 5.25 V and rock steady |
| [ ] | GND | 0.0 V | This is your reference |
| [ ] | CLK | About 2.5 V average | Roughly 2 to 3 V |
| [ ] | DATA | About 3.0 V average | Roughly 2.5 to 4 V, may flicker with the display |
| [ ] | LATCH | About 4.8 V average | Roughly 4.5 to 5 V. Not the supply, even though it is close |
| [ ] | Factory panel | | Display and all buttons work normally |

Averages alone cannot fully separate CLK from DATA. A frequency-counting meter or a logic analyzer can: CLK has by far the most edges.

4. **Check that matters most for this project:** press Power on the panel so the spa turns off. Is +5V still there? Write it down.
   - Still about 5 V: the ESP32 stays awake and can press Power again.
   - Gone: this design cannot restart the spa, because it loses power too. Stop and rethink the supply.
   - Repeat the reading the next time the spa turns **itself** off, and note exactly what the panel shows.

### C5. Board powered, then ESP32

| Done | Setup | Point | Pass |
|---|---|---|---|
| [ ] | Spa unplugged. Connect J1, fit F1, **ESP32 still out**. Plug in the spa | ESP32 5V socket | 4.75 to 5.25 V |
| [ ] | Same | ESP32 GND socket to spa GND | 0.0 V |
| [ ] | Same | ESP32 3V3 socket | Close to 0 V, well under 1 V. Near 5 V means HV and LV are swapped or shorted |
| [ ] | Same | GPIO19, 22, 23 sockets | Close to 0 V, well under 1 V |
| [ ] | Same | Factory panel | Still works normally |
| [ ] | Spa unplugged. Insert the ESP32, already programmed, with **no USB**. Plug in the spa | ESP32 3V3 | 3.2 to 3.4 V |
| [ ] | Same | ESP32 5V, while Wi-Fi is connecting | 4.75 V or more |
| [ ] | Same | LV1, LV2, LV3 | None above 3.4 V |
| [ ] | Spa unplugged. Meter on its fused DC current range, in place of F1. Plug in the spa | Current | Roughly 60 to 150 mA. **Unplug at once if it stays over 250 mA** |
| [ ] | Refit F1 | Panel display | No dimming, flicker, beeping or resets while Wi-Fi is active |

If 5V sags or the display flickers, disconnect the board. The rail cannot carry this load at that Wi-Fi power. A meter is too slow to show Wi-Fi peaks, so the display and the 5V reading are your best clues.

Move the meter's red lead back to the volts jack after the current test. Leaving it in the current jack shorts whatever you probe next.

## D. Safety warnings

### 120V AC

> **DANGER: water and 120V AC can kill. Never open the pump and heater base while it is plugged in, and never tap anything inside it.**

- This project touches **only** the 5V panel cable. If your wiring ever leads inside the pump base, stop.
- Do not assume the 5V side is isolated from the 120V side. One published teardown judged it "good enough" and gave no guarantee. Treat every harness wire as unsafe to touch while the spa is plugged in.
- **Unplug from the wall** before connecting, disconnecting, soldering or opening the box. Turning the spa off at the panel is not enough.
- Never bypass, replace or defeat the GFCI. Test it before each use. If it trips, find the cause. **Never automate a GFCI reset.**
- Nobody is in the water during any test, or the first time the spa restarts under ESP32 control.
- Keep the box, its connectors and every tool well away from the tub, out of splash and out of reach of anyone in the water. A manual for a related Intex spa says to keep electrical appliances at least 11.5 ft (3.5 m) away.
- IP65 resists water jets. It does **not** cover submersion, and it counts only if the gland and every outside connector are sealed too.
- This modification is not UL-listed and probably voids the Intex warranty.

### USB and the spa's 5V rail

> **NEVER plug USB into the ESP32 while it is connected to the spa. This applies even when the spa is switched off or unplugged.**

- USB and the 5V pin feed the same power net. Espressif says to use one supply only, or the board or the supply can be damaged.
- USB can push 5V backwards through F1 into the spa's control board. The fuse will not stop that, because the current is normal in size.
- USB also ties the spa's ground to your computer. If the spa's isolation ever fails, that puts you and the computer in the fault path.
- The 470 Ω resistors do nothing here. They are in the signal lines, not the power line.

**Safe way to program it:** unplug the spa, pull the ESP32 **out of its socket**, take it to your desk, then connect USB. Disconnect USB before it goes back in. After the first load, update over Wi-Fi. Put this label on the USB port: `NO USB WHILE CONNECTED TO SPA`.

### Automatic restart

Hardware alone does not make a restart safe. At minimum, the firmware should:

- Restart only from a plain "off" state, and **never** after an E-code or a high-temperature warning.
- Limit restarts, for example one attempt, then a lockout and an alert to you.
- Not press anything while its reading of the panel is missing or stale.
- Stay off after someone turns the spa off on purpose, and give you a way to disable it.

**One possible cause to check first:** Intex manuals say the spa hibernates after 72 hours of continuous heating and shows `END`. If that is what you see, it is a built-in limit and not a fault.

## Sources

- [nalditopr/intex-purespa-28431-sbh20-esphome](https://github.com/nalditopr/intex-purespa-28431-sbh20-esphome): working build on a 28431E with an ESP32, a BSS138 and GPIO19/22/23. Source of the current measurements and wire voltages
- [jnsbyr/esp8266-intexsbh20](https://github.com/jnsbyr/esp8266-intexsbh20): SB-H20 bus analysis (100 kHz clock, button press pulls DATA low for about 2 µs), plug pinout, parallel wiring, 200 mA fuse
- [YorffoeG/diyscip](https://github.com/YorffoeG/diyscip): connector pinout, and the panel's own buttons connect to DATA through about 1 kΩ
- [caspercze/esp32-intexsbh20](https://github.com/caspercze/esp32-intexsbh20): another ESP32 build, which recommends a fuse of at least 500 mA
- [Espressif ESP32-DevKitC V4 guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html): pin order and the one-supply-only rule
- [ESP32 datasheet](https://documentation.espressif.com/esp32_datasheet_en.html) and [ESP32-WROOM-32 datasheet](https://documentation.espressif.com/esp32-wroom-32_datasheet_en.pdf): 240 mA transmit current, 0.5 A supply, strapping pins
- [JST XH datasheet](https://pcb.mit.edu/labs/lab_01_KiCAD/eXH.pdf): 2.5 mm pitch
- [Intex SSP-H-20-1C manual](https://www.manualslib.com/manual/2133653/Intex-Purespa-Ssp-H-20-1c.html), [Intex SB-H20 repair manual](https://www.manualslib.com/manual/2233144/Intex-Purespa-Sb-H20.html) and [Intex SB-HSWF20-2 manual](https://media.cdn.bauhaus/m/4303448-1/BH_DOC_4303448.pdf): 72-hour limit, fault codes, GFCI and distance rules. These cover the SB-H20 or related models. Follow the manual that came with your 28431EP where they differ
