# Discreet ☕

> **Latest release: V2.4.16 (2 Jan 2027),** for touchscreen [V1.5.7](https://github.com/Discreet-Coffee/Screen_Discreet/releases/tag/v1.5.7). Small change: no false H9 warning in PID only mode. Since V2.4.15 you choose what weighs your shots, there is much more memory free, and the scale answers faster. Using a Bluetooth scale? Choose it once after updating ([release notes](https://github.com/Discreet-Coffee/Discreet_v2.0/releases/latest)). Still on V2.2.1? Please update: it is safer. Report anything odd on the [Discord](https://discreetcoffee.co.uk/discord).

A free ESP32 espresso machine controller: PID temperature control, pressure
profiling, pre-infusion and bloom, a weight stop with a Bluetooth scale or a load cell,
and a web interface served from an SD card. Developed on a Gaggia Classic Pro. It is a
framework, not a kit: fitting it to your own machine is your project.

Website: [discreetcoffee.co.uk](https://discreetcoffee.co.uk) · Join the Discord: [discreetcoffee.co.uk/discord](https://discreetcoffee.co.uk/discord)

[![The espresso machine and its touchscreen during a shot, in a web browser](docs/images/guide/pull-a-shot.jpg)](https://discreetcoffee.co.uk/pull-a-shot)

**Try it before you build it:** [pull a shot](https://discreetcoffee.co.uk/pull-a-shot) with the real firmware and touchscreen, in your browser.

> **Version 2** is a full rewrite of the firmware into separate modules, with fault
> detection and beep codes. Version 1 is at
> [Discreet-Coffee/Discreet](https://github.com/Discreet-Coffee/Discreet) (last release V1.6.1).

---

## Features

- **PID temperature control** with a solid state relay, brew and steam targets
- **Steaming that ends by itself**: the machine notices when the steam valve is shut again, beeps, and goes
  back to brew. Steam left on with nobody steaming goes off after 10 minutes, and the brew switch does not
  start the pump while steam is on
- **Pressure profiling**: closed-loop pump control through a dimmer
- **Pre-infusion** (time and pressure) **and bloom** (a pause with the pump off)
- **Pressure profiles**: JSON files in `profiles/` on the SD card, up to 20 steps, each
  a pressure (jumping or ramping to it) or pump off, for a time, with an optional
  early end on pressure or weight. Each profile has its own temperature and stop weight
  (layout in [`Discreet_V2.0/profile.h`](Discreet_V2.0/profile.h)). "Classic" uses the
  pre-infusion, bloom and pressure settings as before
- **Weight stop** with a Bluetooth scale or an HX711 load cell, and a relay that
  releases the pressure at the end of the shot
- **Predicted weight** for machines with no scale: the weight in the cup worked out from the
  pump. Off until you switch it on, and it learns your machine from your first 5 shots
  ([how it works](https://discreetcoffee.co.uk/predicted-weight))
- **Water tank**: the machine counts the water it uses and asks you to check the tank before a
  shot when little is left. Not empty yet? It reminds you later. Tell it when it is, and it learns your machine. Set
  your tank's size under Settings, Advanced (0 = plumbed in)
- **Tests for a new build**: the new install test checks the pressure one bar at a time, then the valve
  and the heater, and the OPV check compares the pressure sensor with your OPV. A new machine starts
  in Maintenance, at 30 °C
- **Its own Wi-Fi** when it can't reach yours, so it always works
- **Web interface** from the SD card at `http://discreet.local`: live graph, settings,
  light and dark mode, file manager, load cell calibration
- **Safety**: heater locked off above 170 °C, heater-not-heating check, pump cut on
  overpressure, 90 second shot limit, heater and pump off during updates, heater off if the
  firmware freezes. A crash or a freeze never stops the pump in the middle of a coffee: the brew switch does
- **Beeps you can't mix up:** 2 long, something is wrong; 2 short, look at the screen; 1 short, just so you
  know. The touchscreen and the web page say what it is ([all the codes](docs/beep_cheat_sheet.html))
- **Updates over Wi-Fi**, and a safe settings save that survives a power cut

---

## Build guides

The guides are on the website, in the order you need them. The 3D ones play step by step, and you can turn them round.

1. [Plan your build](https://discreetcoffee.co.uk/plan): pick what it should do, and get the parts, the price and the wiring for exactly that
2. [Parts list](https://discreetcoffee.co.uk/hardware): every part, with pictures
3. [Wiring](https://discreetcoffee.co.uk/wiring): the board in 3D, and every pin
4. [Install the firmware](https://discreetcoffee.co.uk/install), and [flash the touchscreen](https://discreetcoffee.co.uk/screen-install) if you have one
5. [Bench test](https://discreetcoffee.co.uk/bench-test): the checks before and after you plug it in
6. [Make the cables](https://discreetcoffee.co.uk/make-the-cables): the few that don't come ready made
7. [Wire it in](https://discreetcoffee.co.uk/wire-it-in): which plugs come off in a Gaggia Classic Pro, and what each one goes on
8. [First boot](https://discreetcoffee.co.uk/first-boot), then [set it up](https://discreetcoffee.co.uk/set-up)

After that there is the [user guide](https://discreetcoffee.co.uk/user-guide), [troubleshooting](https://discreetcoffee.co.uk/troubleshooting) and [all the guides](https://discreetcoffee.co.uk/wiki).

**This is mains wiring.** Work with the machine unplugged, and if you're not confident with mains, ask someone who is.

| Plan your build | The board in 3D |
| --- | --- |
| [![Plan your build, with the Discreet board](docs/images/guide/plan.jpg)](https://discreetcoffee.co.uk/plan) | [![The Discreet board with its modules plugged in](docs/images/guide/wiring.jpg)](https://discreetcoffee.co.uk/wiring) |

### Make the cables

| The tools and connectors | The SSR's cables | All of them, finished |
| --- | --- | --- |
| [![Crimping pliers, wire, connectors, a soldering iron and a screwdriver on a green mat](docs/images/guide/cables_tools.jpg)](https://discreetcoffee.co.uk/make-the-cables) | [![An SSR with two orange mains cables on one side, and a red and black pair to a green plug on the other](docs/images/guide/cables_ssr.jpg)](https://discreetcoffee.co.uk/make-the-cables) | [![The SSR, relay, dimmer and LED driver with their finished cables](docs/images/guide/cables_done.jpg)](https://discreetcoffee.co.uk/make-the-cables) |

The cables in the drawings are not drawn to length. Measure in your own machine, and make them long enough.

### Wire it in

| The heater's plugs go to the SSR | The pressure sensor goes on a tee |
| --- | --- |
| [![Two orange cables from the plugs at the brew thermostat to the SSR](docs/images/guide/wire_heater.jpg)](https://discreetcoffee.co.uk/wire-it-in) | [![A tee in the hose between the pump and the boiler, with the pressure sensor on it](docs/images/guide/wire_pressure.jpg)](https://discreetcoffee.co.uk/wire-it-in) |
| **The plugs go into the board** | **Everything connected** |
| [![Four numbered green plugs in the edge of the board](docs/images/guide/wire_plugs.jpg)](https://discreetcoffee.co.uk/wire-it-in) | [![The open machine, the board, the scale and the touchscreen, all connected](docs/images/guide/wire_done.jpg)](https://discreetcoffee.co.uk/wire-it-in) |

---

## Quick install (no Arduino IDE needed)

**The easy way: [discreetcoffee.co.uk/install](https://discreetcoffee.co.uk/install).** In Chrome or Edge on a computer, one button puts the
firmware on the ESP32 and another fills the SD card. The page then tells you how to start the machine. If it doesn't work
for you, do it by hand as below, and tell us on the [Discord](https://discreetcoffee.co.uk/discord) what it said.

[![The install page: one button for the ESP32 and one for the SD card](docs/images/guide/install.jpg)](https://discreetcoffee.co.uk/install)

<details>
<summary><strong>Or do it by hand</strong></summary>

1. **Flash the firmware.** You need Chrome or Edge, and the file
   **`Discreet_V2.x.y_full_flash_at_0x0.bin`** from the
   [latest release](https://github.com/Discreet-Coffee/Discreet_v2.0/releases/latest)
   (the same file is in this repo as
   [`builds/Discreet_V2_full_flash_at_0x0.bin`](builds/Discreet_V2_full_flash_at_0x0.bin)).
   Use the file with **full_flash_at_0x0** in its name, **not** the `_app.bin`: that one
   is only for updates over Wi-Fi and will not start on a new ESP32.
   1. Plug the ESP32 in by USB and open <https://espressif.github.io/esptool-js/>.
   2. Under **Program**, set **Baudrate** to **115200**, click **Connect** and pick the
      port (often "USB-SERIAL CH340"). It should say "Connected to device: ESP32...".
      **If it says "Failed to connect":** unplug the USB, press and **hold the BOOT
      button** on the ESP32, plug the USB back in, let go of BOOT, then click **Connect**
      again. (The ESP32 only checks BOOT as it starts up, so this puts it into flashing
      mode and it waits there.)

      ![esptool-js: Baudrate 115200, then Connect](docs/images/flash_1_connect.png)
   3. Set **Flash Address** to **`0x0`** (it starts as 0x1000: change it), click
      **Choose file** and pick the full flash file. Leave Flash Mode, Flash Frequency and
      Flash Size on **keep**, tick **Erase all**, and click **Program**.

      ![esptool-js: address 0x0, the full flash file, keep, keep, keep, Erase all, Program](docs/images/flash_2_program.png)
   4. When it reaches 100%, it should reboot and you will hear beeping, provided it is
      plugged in to the Discreet PCB. If it doesn't, press the **EN** (or RST) button.
   5. To check it started (optional): click **Disconnect** at the top, then in the
      **Console** section of the same page set **Baudrate** to 115200, click **Start** and
      pick the port.

      ![esptool-js Console: Baudrate 115200, then Start](docs/images/flash_3_console_start.png)

      Click **Reset** (or press EN). It should show "Discreet V2, built ...". With no SD
      card in yet it also shows "SD card initialization failed!" and gives
      2 long beeps (error E5): that's expected.

      ![Console output: the ESP32 start-up lines, then "Discreet V2, built ..." and "SD card initialization failed!"](docs/images/flash_4_console_output.png)
2. **Prepare the SD card** (FAT32, 32 GB or smaller). Copy everything in
   [`builds/sdcard_ready/`](builds/sdcard_ready) to the root of the card. You don't
   need to edit anything: the Wi-Fi name and password in `config.json` are left empty.
   (You can type them in there if you like: `"wifiSsid": "MyWifi"`, `"wifiPassword": "..."`.)
   The other values are the built-in defaults; change them later on the Settings page.
   A version 1 `config.json` also works as it is (use it in place of this one).
   **When you update the web pages later, do not copy `config.json` again**: it would
   wipe your Wi-Fi details and settings.

</details>

**Start the machine.** With no Wi-Fi set, it runs its own network **Discreet Coffee**
(password `discreetcoffee`). The touchscreen joins it by itself; set the machine's
Wi-Fi on the screen under **Settings, WI-FI, MACHINE WI-FI** and both move to your
network. Or join Discreet Coffee on a phone, open `http://192.168.4.1`, tap
**Settings, WI-FI** and enter your Wi-Fi: the machine joins it straight away. A normal start sounds 1 short beep. On your Wi-Fi,
open `http://discreet.local`, or the IP address shown on the serial
monitor (115200 baud). If it can't join your Wi-Fi it starts Discreet Coffee and
sounds heads-up H8, and keeps trying yours.

**The web page** has the same pages as the touchscreen (Brew, Controls, Settings and
Profiles). On a phone, or any narrow or upright window, it is laid out for a phone. On a
computer, or a tablet held sideways, it switches by itself to the touchscreen's own layout,
scaled to fit the window (never above twice the screen's size). Dark mode is a switch on the
Settings page and is kept by each browser. The Wi-Fi settings and the SD card files are under
Settings. Add it to your phone's home screen to use it like an app.

### What it looks like

The web page on a computer, near the end of a Classic shot: 8 seconds of pre-infusion at 3 bar,
then 9 bar until the weight stop at 36 g. Pictured with a simulated shot. The touchscreen has
the same pages.

![Brew page](docs/images/brew.png)

| Dark mode | On a phone |
| --- | --- |
| ![Brew page in dark mode](docs/images/brew_dark.png) | <img src="docs/images/phone_brew.png" alt="Brew page on a phone" width="260"> |

| Controls | Settings | Advanced |
| --- | --- | --- |
| ![Controls](docs/images/controls.png) | ![Settings](docs/images/settings.png) | ![Advanced](docs/images/advanced.png) |

| Profiles | Building a profile | Editing a step |
| --- | --- | --- |
| ![Profiles](docs/images/profiles.png) | ![Profile editor](docs/images/editor.png) | ![Step panel](docs/images/step.png) |

**Updating later.** The simplest way is the [install page](https://discreetcoffee.co.uk/install) again: both buttons. Your settings are on the
SD card, and it leaves them alone. By hand: flash the new full flash file by USB, then copy the new web files onto the
card, but not `config.json`. If you have the ESP32 developer tools, `builds/Discreet_V2_app.bin`
also goes over Wi-Fi with `espota` (hostname `Discreet`, password `discreet`). The heater and pump
switch off while an update runs.

**A 3-way valve relay fitted?** Since V2.4.0, switch on **3-way valve relay fitted** (Settings,
Advanced), or shots don't let the pressure go at the end.

**Its jumper, L or H.** Since V2.4.8 it can be on either. If a 5 V relay comes on when the machine starts, with the
jumper on L, put it on H and switch on **Its jumper is on H** below that switch (on the web page, not on the
touchscreen). The two must match: the wrong way round, the valve stays shut while you brew.

---

## Building it yourself

The firmware is in [`Discreet_V2.0/`](Discreet_V2.0): open that folder in the Arduino IDE (the
folder and the `.ino` share a name, so it opens straight from a GitHub download).

| Item | Version |
|---|---|
| ESP32 board package (Espressif) | **2.0.17**. The dimmer library does not work with 3.x |
| Partition scheme | **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)**, since V2.4.0. Upload by USB once to change it |
| ArduinoJson | 7.4.3 (version 7 needed: version 6 no longer compiles it, since 2026-12-18) |
| Dimmable Light for Arduino | 1.6.0 |
| MAX6675 library (Adafruit) | 1.1.2 |
| PID (Brett Beauregard) | 1.2.1 |
| NimBLE-Arduino | 2.6.0 |
| HX711 Arduino Library (Bogdan Necula) | 0.7.5 |

You will need to install these libraries manually: in the Arduino IDE, open the Library
Manager (Sketch, Include Library, Manage Libraries), search for each one and choose the
version above.

The host-side tests are in `tests/` (`run_all.sh`, needs Linux, g++, node
and ArduinoJson 7.4.3, the same as the firmware). They run the firmware logic against stand-ins for the hardware.

---

## Hardware

| Function | GPIO |
|---|---|
| SD card CS / MOSI / MISO / SCK | 32 / 25 / 26 / 33 |
| Heater SSR | 13 |
| Dimmer zero-cross (also reads the brew switch) / output | 19 / 18 |
| Thermocouple (MAX6675) CS / CLK / DO | 22 / 23 / 21 |
| Pressure sensor (0 to 12 bar, 0 to 3.3 V) | 34 |
| Buzzer | 4 |
| Load cell (HX711) DT / SCK | 16 / 17 |
| Pressure release relay (its High/Low jumper on L, or on H: see below) | 27 |

---

## Web addresses

All changes use POST with a JSON body: `GET /api/status`, `POST /api/adjust`,
`POST /api/command`, `GET`/`POST /api/config`, `GET /api/limits`, `POST /api/calibrate`,
`GET /api/calibration`, `GET /api/alerts`, `GET /api/profiles`, `GET`/`POST`/`DELETE /api/profile?name=`,
`POST /api/profiles/select`, `GET /api/files`, `DELETE /api/files?name=`, `POST /upload`
(also `POST /api/files/upload`), `POST /api/predict`, `POST /api/tank`, and `GET`/`POST` on `/api/installtest`,
`/api/opvcheck` and `/api/flowtest` (the pump test and learning).

**Upgrading from version 1:** the version 1 addresses (`/getValues`, `/adjust?var=`,
`/getConfig`, `/saveConfig`, ...) were removed. Update the touchscreen
([Screen_Discreet](https://github.com/Discreet-Coffee/Screen_Discreet)) and the SD card
pages (`builds/sdcard_ready/`) at the same time as the machine, or they will not connect.
A version 1 `config.json` is still read as it is.

---

## More

- [`HANDOVER.md`](HANDOVER.md): where the project stands, and how it is laid out
- [`DECISIONS.md`](DECISIONS.md): design decisions, and every difference from version 1
- [`TESTING.md`](TESTING.md): test results and known risks
- [`TODO.md`](TODO.md): the to-do list
- [`CHANGELOG.md`](CHANGELOG.md): what changed in each version
- The touchscreen is a separate project:
  [Discreet-Coffee/Screen_Discreet](https://github.com/Discreet-Coffee/Screen_Discreet)

## License

**Free for your own machine. Not for making money.** From V2.4.0 the code is under the
[PolyForm Noncommercial License 1.0.0](LICENSE). In short:

- **You can** use it, change it, build it and share it, for your own machine, for fun, for study, or for a charity or school.
- **You can't** sell it, sell machines or kits with it, or use it in a business, without asking first. Have something in mind?
  [Get in touch](https://discreetcoffee.co.uk/contact).
- If you share it, pass on the licence and the "Required Notice" line at the top of it.

Versions before V2.4.0 were published under GPL v3 and stay under it. The libraries inside the firmware have their own licences:
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
