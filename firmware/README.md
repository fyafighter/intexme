# Spa restart firmware

Turns an Intex PureSpa Plus (28431EP, SB-H20 panel) and its heater back on after it shuts itself off. Wiring is in [ASSEMBLY_GUIDE.md](../ASSEMBLY_GUIDE.md).

**Status: compiled, and its logic passes simulated tests. It has not run on an ESP32 or a real spa.** The first-run steps below are the real test, so do them all, with nobody in the water.

## What it does

When the spa goes off, it waits 5 minutes, presses Power, waits for a normal temperature reading, then presses Heater if the heater had been on. If the panel showed `END` (the 72-hour heating limit), it waits 30 minutes instead.

It will **stay off** if:

- someone pressed Power on the panel
- automatic restart is switched off on the web page (this is how it arrives)
- the controller itself lost power or rebooted while the spa was off. After a power cut or a GFCI trip, a person has to turn the spa on
- it can't read the panel, or can't read what the display says

It will **lock out**, pressing nothing until you clear it on the web page, if:

- the panel shows any E code
- the water reads above 41 °C (about 106 °F). The panel's highest setting is 104 °F
- the spa shuts off again within an hour of a restart
- it has already restarted twice in 24 hours
- a restart goes wrong: no response after two presses, no temperature reading, or a lost panel signal

Lockouts and the daily count survive a reboot. The times and limits are at the top of `lib/spa/src/RestartController.h`.

### Limits you should know about

- **It overrides the 72-hour rest that Intex built in.** Look at the tub regularly. If you would rather keep that rest, leave automatic restart off.
- It cannot tell whether anyone is in the water, or whether the cover is on.
- It does not set the temperature. Check that the spa remembers yours after a restart.
- Telling "turned off by a person" from "shut itself off" relies on seeing the panel's own button signal. The published builds don't do this, so it is unproven. The controller won't switch on automatic restart until it has seen two panel presses match a power change, and it pauses if it later misses one.
- It has no phone alerts. A lockout shows only on the web page.

## Load it

Do this at your desk with the ESP32 **out of its socket**. Never connect USB while it is connected to the spa.

1. Install [PlatformIO](https://platformio.org/install/cli). The commands below run in this `firmware` folder.
2. Make your settings file, then fill in your Wi-Fi name and passwords. Git ignores it. ESP32 needs a 2.4 GHz network.

   ```bash
   cp include/secrets.example.h include/secrets.h
   ```

3. Connect the ESP32 by USB and load it.

   ```bash
   pio run -e esp32dev -t upload
   ```

4. Watch it start. It prints its address, and says "Can't read the panel", which is right with no spa attached.

   ```bash
   pio device monitor
   ```

5. Open <http://spa-restart.local> and sign in with `WEB_USER` and `WEB_PASSWORD`.

Later updates can go over Wi-Fi. Set `SPA_OTA_PASSWORD` in your shell to your `OTA_PASSWORD` first.

```bash
pio run -e ota -t upload
```

The page uses plain HTTP, so keep it on your home network and don't forward a port to it.

## First run on the spa

Finish every meter check in the assembly guide first. Check C4 step 4 matters most: **if the 5V supply drops when the spa is off, this can't work.**

1. **Reading.** With the spa on, the page should match the panel: power light, heater light, and temperature. "Bad" and "dropped" should barely rise. If there is no reading but the clock count is rising, or the clock count hardly moves, CLK and DATA may be swapped: swap the two pin numbers in `include/config.h`.
2. **Panel presses.** Press Power on the panel to turn the spa off. Wait 10 seconds, then press it again to turn it on. The page should reach "2 of 2". If it doesn't, stop here and send me the page's events. Automatic restart will refuse to switch on.
3. **Pressing.** Turn the spa off at the panel, wait 15 seconds, then choose **Test a restart now**. The spa and heater should come on within about a minute. Check the set temperature.
4. **Staying off.** Switch automatic restart on. Leave the spa on for two minutes, then turn it off at the panel. It should say "Turned off at the panel" and still be off 10 minutes later.
5. **The real thing.** Turn the spa back on and wait for it to shut itself off. Check the page's events afterwards, before trusting it unattended.

## Tests

These run the decoder and restart logic against a simulated spa on your computer. They don't cover the interrupt timing in `src/PanelBus.cpp`, which only the real bus can prove.

```bash
pio test -e native
```

## Sources

The bus protocol was worked out by [jnsbyr/esp8266-intexsbh20](https://github.com/jnsbyr/esp8266-intexsbh20) and [nalditopr/intex-purespa-28431-sbh20-esphome](https://github.com/nalditopr/intex-purespa-28431-sbh20-esphome). Their receive code has a non-commercial licence (CC BY-NC-SA 4.0). This firmware was written separately after reading both, using their published signal timing and bit values, and copies none of their code.
