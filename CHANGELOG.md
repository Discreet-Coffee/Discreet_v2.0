# Discreet V2 machine firmware: changelog

One entry per version, newest first. Each flashed version has a git tag of the same name
(for example `v2.3.11`), so you can see exactly what code was on the machine:
`git checkout v2.3.11`, or compare two versions with `git diff v2.3.10 v2.3.11`.

Each entry says what changed, why, how it was tested, and what was not tested. The
detail is in DECISIONS.md (Skorch's decisions), TESTING.md (test results) and TODO.md:
the item numbers below ("HANDOVER item 35") are the item numbers in TODO.md, which was
section 10 of HANDOVER.md until 2026-12-21.

The touchscreen has its own changelog in the Screen_Discreet repository. Versions that
need each other are named in both.

---

## V2.4.16 (2027-01-02): no H9 in PID only mode

Released on 2027-01-02. Goes with touchscreen V1.5.7, as V2.4.15 did.

- **With PID ONLY on, heads-up H9 ("Brew switch was on at start-up") is no longer given** (Skorch). The brew switch is read through the pump dimmer, and a PID only build has none, so the warning could be false.
- The pump still waits for the switch to be off once after a start-up. So in PID only with a dimmer fitted, and the brew switch on at start-up, it waits without saying why: turn the switch off and on.
- The pressure gauge and settings stay on the pages in PID only (Skorch).
- **Tested:** by GitHub's automatic run of the test suites. **Not tested:** on a real machine (Skorch: too small a change).
- SD card files and touchscreen: no change.

---

## V2.4.15 (2026-12-30): a freeze no longer stops the pump

Released on 2026-12-31 with touchscreen V1.5.7. It holds everything from V2.4.10 on.

- **If the firmware freezes for over a second, only the heater goes off** (Skorch). The pump carries on at the power it had, and when the firmware carries on the shot does too, and still stops at the weight. Before, the pump went off as well.
- While it is frozen nothing watches the weight, the pressure or the 90 second limit: the OPV holds the pressure and the brew switch stops the pump.
- The predicted weight and the tank now count all the water pumped during a freeze, not only the first second.
- **Tested on the PC:** 33 of 33 suites. Flashed to Skorch's machine. Two real coffees on it before the release (TESTING.md): both stopped on their weight. **Not tested:** a real freeze.
- SD card files and touchscreen: no change.

---

## V2.4.14 (2026-12-30): the machine says how strong its Wi-Fi is

- /api/status "wifi" has `signalDbm` (Skorch): the machine's own signal, nearer to 0 is stronger, 0 = not joined. The web page says it in words at the bottom of Settings: excellent (-50 or nearer to 0), strong, good, weak or poor (under -80). Touchscreen V1.5.7 shows both signals.
- **Copy the new `app.js` to the card.**
- **Tested on the PC:** 33 of 33 suites. On Skorch's machine: both signals say good.

---

## V2.4.13 (2026-12-30): the scale answers three times as fast

- **Each new load cell reading counts for 50%, not 20%** (Skorch). A weight put on the scale reads right in about 1 second, not 3. Possible since the HX711 runs on 3.3 V and is steady to 0.03 g.
- **The weight stop uses the same number:** in a shot it is 0.1 s behind the cup, not 0.4 s, so shots stop about 0.6 g lighter at 2 g a second. The weight offset can be lower.
- **Real shots since:** two coffees on 31 December (TESTING.md). With the pump running the weight was steady to 0.05 g on average, 0.2 g at most.
- SD card files and touchscreen: no change.

---

## V2.4.12 (2026-12-30): the display smoothing of V2.4.8 is out

- **`shown_weight` is gone** (Skorch). It hid a load cell that jumped about by up to 5 g. The cause was its HX711 board on 5 V: on the ESP32's 3.3 V it is steady to 0.05 g. The number on the screens now simply stands still until the weight has moved by 0.1 g.
- The weight stop is not touched: it never used that code.
- `loadCellNoiseG` in /api/status stays, worked out more simply: about 0.05 on a good load cell.
- **For builders:** feed the HX711 from 3.3 V. On the version 2 board its socket gives 5 V.
- **Tested on the PC:** 33 of 33 suites, and the weight stop bench is the same as V2.4.9. SD card files and touchscreen: no change.

---

## V2.4.11 (2026-12-30): one choice for what weighs the shots

For touchscreen V1.5.6: an older one can't change it, and shows WEIGHT OFF. **Copy the new web page files to the card:** `index.html`, `app.js`, `app.css`, `alerts.js`.

- **WEIGH WITH: LOAD CELL, BLUETOOTH SCALE, PREDICTED or OFF** (Skorch). CHANGE on the weight tile of the Brew page, on the touchscreen and the web page. It replaces the weighing switch and the predicted weight switch. New setting `weighWith` (0 off, 1 Bluetooth, 2 load cell, 3 predicted, 4 not chosen yet); /api/status has `weighWith`; the commands are weighOff, weighLoadCell, weighBluetooth and weighPredict. `weightOn` and `predictOn` are gone.
- **A new machine weighs with nothing until a load cell answers:** that one then chooses itself, once. After that only the user changes it.
- **Bluetooth only starts when it is chosen.** It used to search all the time, also with a load cell, and took memory for every device it heard. Choosing something else ends the search at the next restart.
- **No backup in the middle of a shot any more:** a scale that fails means no weight stop, so the user ends the shot. It handed over to predicted weight if that was on.
- **After the update:** weighing that was off stays off, and predicted weight that was on is chosen. Anyone with a Bluetooth scale has to choose it once.
- **Tested on the PC:** 34 of 34 suites; the touchscreen's 77 pages.
- **Not tested:** a real Bluetooth scale.

---

## V2.4.10 (2026-12-30): the pump stays on after a crash, and a clean-up

- **A crash in the middle of a coffee no longer stops the pump** (Skorch). After a crash, a freeze or a dip in the power it comes back on at full power and stays on until the brew switch goes off. New error E11: "The machine crashed. The pump is still on and won't stop by itself. You are in control: turn the brew switch off when your cup is ready." There is no weight stop and no 90 s limit then. After an update, the restart button or switching on, the pump is off and waits (H9), as before.
- **7.8 KB more memory free while brewing.** The OPV check and the new install test take the memory for their graphs at the first START, not all the time.
- **Clean-up, no change in behaviour:** `machine_status` is gone, repeated code in `shot.cpp` and `settings.cpp` is merged, and about 1,000 lines of comments are out.
- **Tested on the PC:** 34 of 34 suites; the weight stop bench gives the same as V2.4.9; the pump with the real dimmer library.
- **Not tested on the machine:** a real crash with the brew switch on (E11).
- **Not fixed:** the crash of 30 December itself; its cause is not known yet.
- SD card files: no change. Touchscreen: no change (V1.5.5).

---

## The release of V2.4.9 (2026-12-29): the web page's names

Released with touchscreen V1.5.5. It holds everything from V2.4.7 on. The firmware is the V2.4.9 below, byte for byte the build on Skorch's machine since 28 December.
The names came after the tag `v2.4.9`, so they are in the release's SD card files and on `main`, not in the tag.

**CURRENT on the Controls tab, DEFAULT on the Settings tab.** Changed web file: `app.js`. The touchscreen has the same names from V1.5.5.

- Controls: CURRENT BREW TEMP and CURRENT BREW WEIGHT. Settings: DEFAULT BREW TEMP, DEFAULT STEAM TEMP and DEFAULT BREW WEIGHT (Skorch). Only the names changed.
- **Tested:** the page script checks, and both tabs opened from the real machine at phone and computer width.

## V2.4.9 (2026-12-28) - flashed 2026-12-28, released 2026-12-29

**The weight on the screens stands still on a noisy load cell too.** Only `shown_weight` changed; the page files are V2.4.8's, and the weight stop is not touched.

- **Why.** V2.4.8 on Skorch's machine: idle for 8 minutes, the number still changed 16 to 29 times a minute, mostly in bursts of 1 to 2 g. Real noise comes in bursts, several readings off the same way; V2.4.8 was tested with even noise
  and measured the step from one reading to the next, which a burst hides.
- **The noise is now how far a reading is from the line through the others,** and never more than what counts as a real change, so a cup being put down is not noise.
- The number is held until the average has moved by 1.5 times the noise, and something has been put on or lifted off when two readings are 4 times the noise away (at least 1 g).
- **A clear climb with no shot running is followed as well** (beans or water, a little at a time).
- **Tested on the PC** with 30 seconds of his own noise, recorded before V2.4.8 went on (`tests/data/load_cell_noise_2026-12-28.csv`): 5 small changes in 4 minutes with a cup on it, none with nothing on it, and none from extra bursts like the
  ones on his machine. A shot: 0.32 g from the cup, 95% of the time under 0.75.
- **On the machine** (Skorch's, over Wi-Fi): settings and tank count kept, no alerts. Watched for 9 minutes while it heated from 30 to 90 C: the number changed 15 times in all, where V2.4.8's changed 16 to 29 times a minute, and
  10 of those were just after his scale's board had restarted (TESTING.md). It showed -450 g for an instant once, when two dead readings came one after the other.
- **Real shots since:** four coffees on 29 December (TESTING.md): the weight stop, the relay on H and the pressure release worked.

## V2.4.8 (2026-12-28) - flashed 2026-12-28, released in V2.4.9

**A steady weight on the screens, and a valve relay that works on 5 V.** Any touchscreen from V1.5.0 on: it shows the machine's number as it is. Changed web files: `app.js`, `app.css`.

- **The weight on the displays no longer jumps about** (new: `shown_weight`). Skorch, on his new board: "just having it jumping around all over the place looks a bit crap", and "you normally put something on a
  commercial scale and it takes half a second for the numbers to appear". It now does what those scales do (the ideas are in Ohaus's and Hobart's patents, US4782904 and US4379495):
  - still: the average of the last 2 seconds, held until it has moved by more than the readings jump about by themselves;
  - something put on or lifted off: the old readings are thrown away, and the new weight is there after three or four readings, with no weights in between;
  - in a shot: the end of the straight line through the last 3 seconds, so the number climbs evenly and does not trail behind the cup;
  - no shot running: less than 1 g that stays is slowly taken as the new zero, so an empty scale says 0.0.
- **The weight stop is not touched.** It keeps its own smoothing. 5,984 shots, real and made up, stop at the same moment as in V2.4.6, to the reading (`fuzz` in the workspace's scale bench: the same fingerprints).
- **`loadCellNoiseG` in `/api/status`:** how much one reading differs from the next by itself. About 0.05 on a good load cell, so it shows whether a change to the wiring helped.
- **The valve relay's jumper, L or H, is a setting** (`valveRelayHigh`, off = L as always; the commands `valveRelayHigh` and `valveRelayLow`; "Its jumper is on H" under "3-way valve relay fitted" on the web page, not on the
  touchscreen). Skorch's new 5 V relay came on at start-up with its jumper on L: the ESP32's high is 3.3 V, which such a module may take for a low when it runs on 5 V. On H there is no such trouble.
  It replaces `kValveRelayActiveLow` in `pins.h`.
- **At start-up the relay's pin is left alone until the settings are read,** then driven to "off", the right way round. With no signal a relay is off whichever way its jumper is.
- The install test's advice when the pressure would not go now mentions the jumper.
- **Tested on the PC:** 34 of 34 suites (new: `shown_weight`, on the 13 logged shots with noise added), a whole shot on the real firmware with the relay on H, and on the virtual machine the relay's switch and a noisy load cell
  on the phone page in a browser. With noise as on his new board, the still number changed in 0% of the looks (it was 91%), and in a shot it stepped back 1.7 times a minute (it was 32).
- **On the machine** (Skorch's, over Wi-Fi, the relay's jumper on H and the setting switched on straight away): all 18 settings and the tank count kept, no alerts, lowest free memory 30 KB. His load cell measured, idle, before the
  flash: each raw reading 0.45 g off on average, in short bursts (about 0.05 g in December). The number on the screens changed 14 times in 45 seconds, by up to 1.1 g; before, at almost every look. Better, not still: the bursts were
  not in the noise it was tested with.
- **Not tested:** a shot on the real machine. A very noisy load cell can still hold up a shot with E10 (on the PC: at 1.5 g a reading in about 1 of 8, at 0.4 g in none). That needs the wiring put right, not smoothing.

## V2.4.7 (2026-12-28) - flashed 2026-12-28, on Skorch's machine only

**A quick change for his new 5 V relay, with its jumper on H:** `kValveRelayActiveLow = false`. Not tested on the PC first, at his request, and never released: on every other machine the relay would be the wrong way round.
Replaced by the setting in V2.4.8. After it: "it seems to be working now".

## V2.4.6 (2026-12-27) - flashed and released 2026-12-27

The release holds everything from V2.4.1 on.

**The water tank question: not empty yet, it's empty, or refilled.** Goes with touchscreen V1.5.4; older ones still work, with their old buttons. Changed web files: `index.html`, `app.js`, `api.js`, `app.css`.

- **Why.** Skorch, with his own tank low: it "was kind of like below a third, so I didn't really feel like I could tap a third", and when he turned the brew switch off the question was gone before he could answer.
  The third he had chosen earlier had also taught the machine a wrong rate (0.79; it was 1.09).
- **NOT EMPTY YET: NEXT SHOT, IN 3 SHOTS or IN 5 SHOTS.** The shot goes ahead, and that many shots later it asks again. Flushes and tests do not count, and it is remembered when the machine is switched off.
- **IT'S EMPTY** (as low as you want it to go): no shot, the count goes to nothing, and the machine learns how fast this tank empties. This is the only answer that teaches it now. Then the screen says to fill the tank and tap when it is full.
- **I'VE REFILLED IT:** for a tank that was filled without telling the machine. It asks once more, counts from full, and starts the waiting shot.
- **The question stays** when the brew switch goes off, until it is answered or the switch goes on again. Off and on within 10 seconds still carries on, for a machine with no touchscreen.
- 1/3, 1/2 and 2/3 are gone, under CONFIGURE TANK SIZE too: there it is IT'S EMPTY NOW, for a tank that ran dry with no warning.
- `POST /api/tank`: `{"action":"continue","shots":3}`; `left` with part 0 also calls off a waiting shot; `refilled` also starts it. `/api/status` has `tank.remindIn`, and `tank.ask` can now be true with the brew switch off. `remindIn` is in `/tank.json` too.
- **Tested on the PC:** 33 of 33 suites, the whole tank story on the virtual machine with the real touchscreen program and with the phone page in a browser, and every phone card at 360 and 384 wide. ESP32 build 1,284,461 bytes, no warnings.
- **On the machine** (Skorch's, over Wi-Fi, with the page files): all 18 settings and the tank count kept, no alerts. The question itself on it: not yet.

## V2.4.5 (2026-12-27) - flashed 2026-12-27

**Purging the steam wand before the beep is not steaming.** Touchscreen V1.5.3 is still the right one.

- **Why.** On his first jug with V2.4.4 Skorch purged the wand on the way up, at about 115 C, to get the water out, "a lot of people do that", and the screen said that he was steaming. Now nothing changes on it until the
  first beep: it goes on saying that it is heating up.
- **It always beeps when it is ready.** V2.4.4 left the beep out if the valve happened to be open at that moment.
- **A valve that is still open at the beep** counts as steaming from the beep on, so shutting it within 10 seconds finishes nothing, and opening it a little early for the jug is all right.
- **Tested on the PC:** 33 of 33 suites, with both of his real jugs in them (the second read off his photo of the touchscreen's graph), and the story on the virtual machine with a purge before the beep.
- **On the machine:** settings and tank count kept, no alerts. A purge on it: not yet.

## V2.4.4 (2026-12-27) - flashed 2026-12-27

**Steam made simple: full power, steam at the beep, and only the pressure says when it is over.** Touchscreen V1.5.3 shows that pressure; older ones carry on as they were.

- **Why.** On V2.4.3 the machine's own steam thermostat cut the heater again (27 December, 17:25, at 135.5 C as shown): stopping in time does not work. Skorch: "we'll just have it that the user has to steam when he hits the beeps",
  and "when you're steaming, the heat is just on 100% of the time". The model of the boiler and everything that hung on it is gone.
- **The heater** is on all the time in steam mode, and off only at 10 C over the steam temperature (145 with 135 set), or at 165 at the sensor. The PID has no say in steam mode. E6 is as it was.
- **The end of steaming:** the pressure drops when the valve is opened, stays down for 10 seconds or more, and doubles when it is shut: back to brew, two short beeps. On the log of his real jug, finished about 2.5 s after shutting.
- **Temperature alone was tried first** (his own idea) on the log of that jug, with 270 settings: none worked. It climbed faster while he steamed (2.5 C in 4 s) than after he shut the valve (2 C in 4 s).
- **E7 (heater not heating)** counts in steam mode only until it has been at steam heat. After that the heater is on and the temperature does not rise, which would have locked the heater after 5 minutes.
- **PID only:** it no longer finishes by itself, because there may be no pressure sensor. BREW or CLOSE ends it, or the 10 minutes.
- `/api/status` has `steam.boilerBar` all the time now, for the graph; the numbers of the model are gone.
- **Tested on the PC:** 33 of 33 suites, with the logs of the jug and of both thermostat cuts, and the story on the virtual machine with the real touchscreen program.
- **Weaker, and known:** if the thermostat cuts in during the jug, there is no heat to double the pressure when the valve is shut. It then finishes once the heat is back: 24 to 26 s later on the PC. A valve turned well down can be taken for shut.
- **On the real machine** (Skorch, 27 December, his photo of the graph): a whole jug of about 38 s, started at the beep. Back to brew by itself about 1.5 s after the valve was shut. The temperature rose from 131 to 140.5 C and the
  machine's own thermostat does not seem to have cut in. One fault: a purge before the beep was called steaming (V2.4.5).

## V2.4.3 (2026-12-27) - flashed 2026-12-27

**The heater stops in time in steam mode, and the pressure says when the steam valve is open.** From Skorch's first logged steaming, on V2.4.2. Touchscreen V1.5.2 is still the
right one. No web files changed.

- **Never too hot for the machine's own steam thermostat** (Skorch: "as soon as the boiler hits 140, it trips the second thermostat... we need to make sure it never hits 140"). Waiting at steam heat, the
  heater went off at 136 C, the heat that was already on its way took it to 139, and the thermostat cut in: 70 seconds without heat, until it had cooled down to 110. The model that watches the steaming knew
  within 0.3 C how far it would still climb, so now the heater stops when that would be 1 C over the target (2 C while the steam valve is open).
- **The steam valve, by the pressure.** Shut, the boiler was at 2 to 12 bar; open, at 0.8 to 1.0; and it doubled within a second and a half of being shut. So an open valve is noticed within
  half a second, and the end about 3 seconds after it is shut (V2.4.2: 7 seconds). The missing heat is the second opinion, for a valve that is only turned down, and it still decides by itself
  where the pressure sensor cannot see the boiler (PID only).
- **The thermostat cutting in is no longer taken for steaming.** On V2.4.2 no heat arrived, so it looked like steam, and when the heat came back like the end of it.
- **From 10 seconds of steaming it counts** (it was 20), so small jugs end by themselves too. Purges do not count, however many.
- **The brew switch while steam is on:** with the 3-way valve relay fitted the group valve stays shut as well. The switch opens it, which would let the steam out through the group.
- Cooled down by more than 15 C in steam mode (the thermostat, or a lot of steam): it says that it is heating up again, and beeps when it is ready.
- E7 (heater not heating) only counts the time the heater is really on. Until now that was the same thing.
- **Tested on the PC:** 33 of 33 suites, shot_vs_prototype 0 differences. Both logs of the real session are in the tests: a purge and the jug are noticed within 0.3 s, it finishes 2.5 s after the valve was shut, the
  thermostat is not taken for steaming, and the heater would have stopped 8.8 s before it cut in, for 136 C. Thousands of pretend sessions on 20 boilers fitted to those logs (within 0.8 C on the way up, through the
  thermostat and back): the thermostat cuts in in 0 to 0.1% of them, purges finish nothing, the end is noticed in 97 to 100%. The whole story on the virtual machine, with the real touchscreen program.
- **Weaker:** a valve that is turned down to half or less can be taken for shut (up to 1% of the pretend sessions).
- **On the machine:** settings, tank count and profiles kept, no alerts. Real steaming with it: the thermostat cut in all the same, 12 s after the beep, so V2.4.4 does it another way.

## V2.4.2 (2026-12-27) - flashed 2026-12-27

**Steaming: the machine notices when you have finished, and goes back to brew by itself.** The touchscreen's part of it needs V1.5.2; older ones carry on
as they were. V2.4.1 (below) is in here too: it was never on a machine. No web files changed.

- **It knows when you are steaming** (Skorch's idea). There is no sensor on the steam valve, but the temperature gives it away: with the valve open it hardly
  climbs, however hard the heater works, and once the valve is shut it shoots up. When it has been shut again the machine goes back to brew, beeps (2 short)
  and says "Steaming finished: now flush the boiler". For a second jug: tap STEAM again. A short purge of the wand does not count, and with a very small
  jug (under about 20 s) it may stay in steam mode, as before.
- **How.** Going by the climb alone took the steam away in the middle of the jug in 5 to 20% of the pretend sessions: just after "steam ready" the heater
  also works hard with the valve shut, because the water is still catching up with the metal the sensor sits in. So a small model of a boiler with its
  valve shut runs beside the real one and gets the same heat (`steam_watch`). What the real one lacks went out as steam. The model was made from recordings
  of Skorch's machine, and it learns how strong the heater is each time the boiler warms up for steam.
- **Steam left on, and nobody steams for 10 minutes:** back to brew (1 short beep). It used to stay at steam heat until somebody switched it off.
- **The brew switch while steam is on** used to pull a normal shot, at 135 C. Now the pump stays off (2 short beeps) until the switch has been off once, also
  when steam mode ends in between. FLUSH does start it. A shot that is already running when STEAM is tapped runs on. PID only is as before.
- **STEAM and FLUSH** are never on together: the last one tapped counts.
- **"Steam ready"** now beeps every time STEAM is tapped, also when the boiler is still hot. Before, only once it had cooled by 20 C.
- New: good news 7, 8 and 9, and "steam" in `/api/status`: the state, whether the pump is held, and three numbers for the log of a test (the heat that is
  missing, the strength of the heater, and what the pressure sensor reads).
- **Tested on the PC:** 33 of 33 suites, shot_vs_prototype 0 differences. New: `steaming` (three pretend boilers with a steam valve, and Skorch's own steaming of
  22 December 2026) and a whole-firmware session from STEAM to the next shot. On his recording it notices him steaming, never takes the steam away, and would have
  finished 9 s after he stopped. On thousands of pretend sessions with boilers like his: the steam taken away too early in at most 0.13% of them (one purge, then
  the milk), and the end noticed about 12 s after the valve is shut, 17 s at the most in 9 out of 10. The whole of it was also played on the virtual machine with the real touchscreen
  program.
- **Weaker, on the same pretend sessions:** two purges with a pause between them, and then waiting (8% finish by mistake: tap STEAM again); opening the valve before
  "steam ready" (the end is noticed in 75%); boilers very different from his (1 to 3% too early).
- **On the machine** (Skorch, 27 December, logged 4 times a second): the first jug, 42 seconds, was noticed, and it went back to brew by itself 7 seconds after the valve was shut. Then FLUSH for
  21 seconds until the screen said cool enough (103 C), and it settled at 88 to 92 C for a target of 90. Before that, waiting at steam heat, the machine's own thermostat cut the heater at 139 C, and
  this version took that for steaming: see V2.4.3.

## V2.4.1 (2026-12-25) - built, not on a machine yet

**A hand or a spoon on the scale no longer ends a shot early.** Works with touchscreen V1.5.0. No web files changed.

- **What was wrong.** In the middle of a shot the machine waited until the weight had been still for half a second, and then believed it. A hand resting
  on the scale is still too, so its weight counted as coffee: the shot stopped early, or the scale was given up on (H3) and the shot did not stop by itself
  at all. It was found on the website's pretend machine, never on a real one. On Skorch's 16 logged shots, with a pretend hand of 25 to 300 g on the load
  cell for up to 2 seconds, only 1 shot in 3 stopped where it should. A light touch of a second was enough. A profile step that waits for a weight was
  fooled by one knock.
- **Now:** a weight that goes up faster than the pump could make it (12 g a second) is not coffee, however still it is. Until it has gone, the shot goes by
  the pace the coffee had just before, so it still stops at about the right weight. Something left on the scale for 8 seconds is H3, as before: no more
  weight stop, or predicted weight takes over once it is set up (from the coffee, not the spoon). Profile steps go by the same weight.
- **A Bluetooth scale whose link hangs** and then catches up in one go is not taken for a hand.
- **The same as before:** a shot with nothing on the scale but the cup stops at exactly the same moment as with V2.4.0 (3,200 replays of the 16 logged
  shots, with both kinds of scale, and 2,784 made-up ones). A lifted cup is still H3, and so is a scale that jumps about.
- **Tested on the PC:** with that pretend hand, for up to 4 seconds, every logged shot now stops within about 3 g of where it should (3.2 g at the very
  worst, nearly always within 1 g). On the pretend machine, with the whole firmware, 60 shots with a hand on the scale all stopped at 36.4 g, as with
  nobody near it (3 of the same 60 with V2.4.0). New tests in `scale`, `predicted_weight` and `shot_new_features`, which V2.4.0 fails. Four old checks
  let the weight leap from 0 to 40 g at once, which is exactly what is no longer coffee: they check the same as before, with coffee that arrives as coffee
  does.
- **Not tested:** a real hand on a real scale. Light things (under about 10 g on a load cell) are still taken for coffee, as before.

## V2.4.0 (2026-12-24) - public release

**Everything since the last public release, V2.2.1 (9 December).** Works with touchscreen V1.5.0. The detail is in the entries below.

- **Safer than V2.2.1:**
  - a thermocouple board whose data line fails (it reads 0.0 C) now switches the heater off; it used to run it flat out until E7, 5 minutes later;
  - if the main loop freezes for 1 s, or a slow web page holds it up, the heater and pump go off until it carries on;
  - the heater goes off while a file uploads;
  - after a restart the pump waits until the brew switch has been off once (H9);
  - on the machine's own network, the home Wi-Fi password and the settings files are hidden;
  - commands sent by other websites are refused. A page open in a browser at home could turn steam on, change settings or upload files. The machine compares the browser's Origin header with its own address and answers 403. Its own pages, the touchscreen, curl and scripts are not affected; a builder's own web page on another address would be;
  - a failed upload says so and never leaves half a file: it arrives as `/upload.tmp` and takes its own name only once all of it is on the card.
- **New:** the new install test (pressure, valve, heater), Maintenance built in (30 C, where new machines start), the OPV check, predicted weight with learning (off until switched on), a switch that turns all weighing off, three starter profiles, "last restart" on the web page.
- **New: the water tank** (Skorch, 2026-12-23). There is no sensor: the machine counts the water the pump moves since the last TANK REFILLED (a button on the Brew page, with a full-screen question first), in shots, flushes and tests, and keeps the count on the card. It counts a little high under pressure, on purpose: the first warning comes early rather than after the tank is dry, and one answer puts it right.
  - With under 0.3 l left (about 3 shots, each with a flush; a quarter of a small tank), the next shot waits and asks for the tank to be checked: CONTINUE WITH SHOT or CANCEL SHOT. Two short beeps. Turning the brew switch off and on again within 10 s also carries on, so a machine with no touchscreen is never stuck. A flush never asks.
  - Below that it can be taught: if no water was added since TANK REFILLED, tap what is really left (1/3, 1/2, 2/3). That sets the level and how fast this machine empties its tank (kept until a new pump test, which changes the count). The same is under Settings, Advanced, with EMPTY for a tank that ran dry with no warning.
  - CONFIGURE TANK SIZE is there too, in the OPV tile: 2.1 l to start with (Gaggia Classic Evo Pro). 0 = plumbed in, never asks. Not in PID only: the machine does not run the pump then.
  - New: `tank.h`, the setting `tankLitres`, `/tank.json` on the card, `POST /api/tank`, "tank" in `/api/status`.
- **Beeps you can't mix up** (Skorch, 2026-12-23: "it's impossible to know what the error beeps mean because they just happen so fast"). A beep now only says how serious it is, and the touchscreen and web page say what it is, with the same codes as before (E3, H1...):
  - **2 long:** something is wrong (every error);
  - **2 short:** look at the screen, it needs you (every heads-up; the Maintenance and low water questions; a test that wants you to do something);
  - **1 short:** just so you know (Wi-Fi, scale, steam ready, a test passed). A normal start is one short beep.
  - It was a count for every code, up to 12 beeps for E10. With no SD card the web page now says "No SD card (E5)" in place of "File not found", as the page itself is on the card.
- **The new install test after its first full run on a real machine** (Skorch, 2026-12-23: everything passed, one valve click, no restart). 80 C took 3 min 41 s, because it had to hold within 2 C for 30 s. Now each temperature passes when the boiler got there, peaked and is coming back down with the heater off, which shows that the heater switches on and off. Staying within 2 C for 30 s still passes, for a boiler that hardly goes over. Up to 15 C over is allowed (was 10; his went 8 over at 40 C). It stops at 20 C over, as before. After the pressure part a full-screen TURN THE BREW SWITCH OFF replaces one line of text, and a failed test gives 2 long beeps.
- **The new install test lists each pressure** (Skorch, 2026-12-24: "just so we know that it's not overshooting and actually stopping and not just ramping up"). 3 to 10 bar are listed one by one above the valve and the temperatures, on the web page and the touchscreen. Each passes only once the pump has stopped there and the pressure has stayed for 2 seconds, and says what it held. Losing more than 1.5 bar in the 2 seconds was a leak already; now climbing more than 1 bar fails too, because the pump has not stopped (the dimmer). On his machine it climbs 0.3 bar at most. New: `held` in `/api/installtest`, and a line for each pressure in the file on the card.
- **A new Wi-Fi page** on the web page (Settings, WI-FI). Type the name and password, and the machine tries them at once and says whether it joined (`POST /api/wifi`, which the touchscreen has used since V2.2.1). It was the last page in the first look: a long black page with every setting on it, a SAVE that needed a restart, and no word about a wrong password. The other settings on it have pages of their own. `base.css` and `global.css` are gone.
- **The old CHECKS page is gone** (`checks.html`). Its three tests have their own buttons on Settings, Advanced, and the only way left to reach it was BACK on the OPV test. BACK on that page and on FILES now goes to the page you came from.
- **A new licence, non-commercial** (Skorch, 2026-12-23): PolyForm Noncommercial 1.0.0. Free to use, change and share for your own machine; selling it or using it in a business needs permission. Versions before V2.4.0 stay under GPL v3. The libraries' own licences are in THIRD_PARTY_LICENSES.md. The PID library goes to 1.2.1: the same code, with its licence line put right.
- **Predicted weight: a better formula** (2026-12-23). Skorch's 13 logged shots, replayed as if predicted weight had stopped them: the old formula was only right at the end of a 36 g shot (typically 6 g off there, 13 g at worst), and at 25 or 45 g typically 11 g off. It took a fixed loss for every second above 7 bar, but really each bar takes some of the pump's power away, so its prediction rose at half the speed of the cup. Now the flow is worked out that way (`predict.h`): typically 4 to 5 g off at every target from 20 to 45 g, 53 of 65 within 5 g. Each machine learns one number instead of two: how much water never reaches the cup (built in: 41 g). His OPV tests, which it was not fitted to, climb the way it says. A new test replays the 13 shots through the firmware on every change (`real_shots`). Numbers and shot lists from before this version are not used; the machine learns again.
- **The water tank** counts 10% more than the pump table until it has been told how much is really left, so the first warning is still early now that the count itself is better.
- **Skorch's answers to the open safety questions** (2026-12-23):
  - 12 bar is the highest pressure anywhere (Controls allowed 13);
  - E2 watches only the start of a shot: about 12 bar within the first 3 s, held for 2 s, means a blind basket was left in, the solenoid did not open, or the sensor is faulty. Reached later it is not an error, so a 12 bar profile runs, with the OPV holding it. The pump cut at 0.3 bar over the target is unchanged. A sensor that fails part way through a shot is now caught at the start of the next one;
  - TARE is ignored during a shot: it looked like a knocked cup and turned the weight stop off;
  - START on the pump test, the OPV test or the new install test, and no brew switch within 10 s: it beeps twice, resets the test and says so. It used to wait for good (the install test for 10 minutes), so a later shot could run the test. A pump test stopped part way can still be carried on for 10 minutes;
  - PID only: the pump gets full power, so the brew switch works it as on a standard machine. It was left at its last power, 0 after a restart. If the brew switch is on at start-up the pump waits and H9 says so, as in the other modes, and the pages say PID only instead of a pump power of 255;
  - left as they are: no time limit on a flush, and the steam limits.
- **No more load cell that isn't there** (safety question S10). With nothing connected, the load cell's data pin floats on an ESP32 and can look like a load cell that reads 0 g for ever; then predicted weight would never be used, on exactly the machines it is for. Now only a real board can be found. With a load cell fitted nothing changes. (Found by reading the library: whether it ever happened on a real machine is not known.)
- `/api/status` "wifi" has `homeName`: the Wi-Fi it is on or trying to join (never the password), for the touchscreen's Wi-Fi pages.
- **The weighing switch** on the web page is in the middle of the weight card, under the target weight (Skorch, 2026-12-23). On a phone it sat on top of the ring.
- **The web page on a phone, tidied up** (Skorch, 2026-12-24, from pictures of his phone). CALIBRATE stuck out of its tile, some buttons were only as wide as their words, and labels broke over three lines. Now SAVE sits beside the third dial, a tile with words and switches takes the whole row with its two buttons side by side, and the buttons of two tiles in a row line up. Every page and pop-up was measured at 360, 384 and 430 wide, in light and dark: nothing sticks out, is cut off or overlaps. On a computer it looks the same as before.
- **The graph's weight line starts at 0** (Skorch, 2026-12-24). Until the scale has been zeroed for the shot it reads the cup, and that drew a green line from the top of the graph to the bottom. Now the line starts with the pump, and only goes where coffee can take it: 8 g a second, the machine's own limit, and 4 g for the scale. A knock or a cup that slides off leaves a gap. The 13 logged shots still draw in full. The same on the touchscreen, V1.5.0.
- **Changed:** the Defaults page is now called Settings, with PID and Advanced pages of its own (Skorch, 2026-12-24; it was called Tuning in the test versions). Themes are gone (light and dark stay).
- **More room for the program:** 1.9 MB of the chip instead of 1.25, taken from a file area that was never used (the files are on the SD card). The program was at 97%, now 65%. Skorch, 2026-12-22.
  - Only a USB flash can change a chip's layout, so it comes with the full flash file ("Minimal SPIFFS (1.9MB APP with OTA)").
  - A machine updated over Wi-Fi keeps the old layout and works the same, until a later version is bigger than 1.25 MB.
- **Predicted weight learns only from real shots.** While learning, everything the brew switch did was counted. With Skorch's six
  real shots loaded, one 3 second flush by hand into a cup on the scale moved the numbers from 17.4 g + 1.86 g/s to 6.4 g + 2.28 g/s,
  up to 5 g out on those shots; five flushes, up to 7 g. Now under 5 s of pumping is not a shot (the rule the cup question already had): not logged, no
  report. A shot that ended in an error (E1, E2, E8), or left under 5 g on a scale (a backflush), is listed but not learnt from.
  Typing 0 as a cup weight leaves a shot out. The page crosses those out.
- **BACK TO THE BUILT-IN NUMBERS starts again.** The old shots stayed in the list, so the next shot brought the old numbers back.
  They are now forgotten (the files stay on the card) and the 5 learning shots start over. **The same after SAVE PUMP TEST:** the
  shots so far were counted with the old pump numbers. The web page asks first.
- **Every shot that counts makes the numbers, up to the newest 20** (Skorch). The list still shows 30. The pages now say that up to about 5 g either way is normal, that there is no need to learn again for every bag of beans, and to check with scales every few weeks.
- **The brew switch on again within 3 s of a shot** wiped that shot's water before it was logged. Kept now.
- An answer over 30 g from the prediction is still refused, but the message now says where to type it in if it is right.
- The learning sum itself is unchanged: tried on every combination of the 13 real shots, the only other one that also suited a
  different machine was half a gram better at most.
- **Upgrading from V2.2.1, please read:**
  - **a 3-way valve relay fitted? Switch "3-way valve relay fitted" on (Settings, Advanced)**, or shots no longer let the pressure go;
  - update the touchscreen (V1.5.0) and the web files on the SD card at the same time. Do not copy config.json over your own.
- Otherwise the code is V2.3.17 (below) with the new version number and two small fixes: on a computer the web page's "Last restart" was cut off (it is now on the first of the two lines at the bottom of Settings), and H7 names the Settings page, not Defaults. V2.3.17 was never flashed on its own.
- Skorch, 2026-12-22: "it is close enough, release it". Improvements follow as V2.4.x.
- Tested: 31/31 suites (new: the tank, a start-up with it nearly empty, and the 13 real shots), shot_vs_prototype 0 differences. New checks for the learning, the uploads, other websites, E2, TARE, PID only and forgotten tests. ESP32 build 1,287,744 bytes (65% of the new layout). In the full flash file only the partition table differs from V2.2.1's start-up section.
- **Not tested on a real machine:** the answers above, how closely the water count follows a real tank (the low water question itself was tried by Skorch on 24 December), the learning, failed uploads, a real flush since the V2.3.15 fix, a restart with the brew switch on (H9), the version 2 circuit board, 60 Hz mains.
- Web files changed since V2.3.16: `config.html`, `config_page.js`, `alerts.js`, `index.html`, `app.js`, `api.js`, `app.css`, `upload_page.js`, `calibrate.html`, `calibrate_page.js`, `opv.html`, `opv_page.js`, `install.html`, `install_page.js`, `upload.html`; gone: `checks.html`, `base.css`, `global.css`. (All 21 files are in the release's SD card zip.) Since V2.2.1: nearly all of them.

## V2.3.17 (2026-12-22) - never flashed on its own, went out in V2.4.0

**The pump never starts by itself after a restart.** Works with screen V1.4.16. TODO item 40 (c).

- Before: a machine that restarted with the brew switch on (a power dip, a power cut) started a new shot as soon as it was back, for up to 90 s.
- Now the pump waits after every start-up until the brew switch has been off once. With the switch off, as normal, that is over in about 0.1 s. With it on, heads-up H9 (nine short beeps, then a long one) says "Brew switch was on at start-up" and what to do, after 1 s. Flush mode and the tests wait too. In PID only nothing is said.
- Tested: 28/28 suites (new checks in the shot tests, and a whole-firmware restart with the switch on), shot_vs_prototype 0 differences. Five test files now start the pretend machine with the switch off first, as they turned it on at once. ESP32 build 1,272,417 bytes (97%).
- **Not tested on the machine.**
- Web files changed: none.

## V2.3.16 (2026-12-22) - flashed 2026-12-22

**More free memory, and a test failure that had been hidden.** Works with screen V1.4.16. TODO item 40 (e).

- Why: H7 (memory low) came up on V2.3.14. Opening the web page in a browser takes a lot of memory for a moment, and there was less to spare than in early December. Not a leak: it all comes back.
- `flow_lab` borrows its 4 KB buffer for the shot list at start-up only, instead of keeping it. `/api/profile` uses the profile module's buffer (`profile::loadJson`) instead of a second one of 6 KB. Nothing the user sees changes.
- Measured on the machine, idle: 47 KB free before, 60 KB now. The lowest during fresh page loads: 19.1 KB before (2 loads), 22.1 KB now (3 loads). The warning is at 20 KB, so **page loads are still close to it**; not measured with a Bluetooth scale connected.
- **Tests:** `whole_firmware_scenario_5` had been failing since V2.3.13 and was counted as a pass, so "28/28" in the entries for V2.3.13 to V2.3.15 was really 27. Scenarios 1 to 5 never returned their result. The test was out of date, not the firmware: it expected the valve relay to click with "relay fitted" off. It now runs a whole shot both ways. `run_all.sh` fails any suite that prints FAIL.
- Tested: 28/28 suites with the corrected runner, shot_vs_prototype 0 differences. ESP32 build 1,272,057 bytes (97%), globals 97.7 to 86.6 KB. On the machine: flashed, idle at 30 C, the shot list and profiles still there, no alerts.
- Web files changed: none.

## V2.3.15 (2026-12-22) - flashed 2026-12-22

**FLUSH works even if the brew switch gets there first.** Screen V1.4.16. TODO item 40 (d).

- What happened: Skorch tapped FLUSH, the card said "Turn the brew switch on" at once, and he did, within about 2 seconds. The switch reached the machine before the command, and a shot only looked at flush mode when it started, so it ran a normal shot at 116 C.
- The web page (and the screen) now say GETTING READY... and to leave the brew switch off until the machine confirms flush mode. No answer in 8 s: the card closes and says so.
- The machine: flush mode coming on within 5 s of the brew switch (`kFlushLateMs`) turns the shot that has just started into a flush. Later than that the shot carries on. A cancelled shot, a finished one or a test is left alone.
- A shot that became a flush is dropped from the learning log, and no cup weight is asked.
- Tested: 28/28 suites (new checks for all of the above), shot_vs_prototype 0 differences. ESP32 build 1,273,273 bytes (97%). The page was looked at in a browser against a pretend machine. On the machine: flashed over Wi-Fi, 2 web files byte-identical, idle at 30 C, no alerts.
- **Not tested: a real flush on the machine.**
- Web files changed: `app.js`, `index.html`.

## V2.3.14 (2026-12-22) - flashed 2026-12-22

**The new install test after its first real run: a restart is explained, one valve click, clearer steps.** Screen V1.4.15. TODO item 39.

- What happened: on Skorch's machine the pressures were tested, then the Maintenance question appeared. The machine had restarted (`lastRestart`: brownout, the power supply dipped), so the test was forgotten with the brew switch still on. No results file had been saved, so exactly when is not proven; the first valve click comes right after the pressures. Someone on the Discord also reported a brownout on switching the valve.
- The test keeps its place on the card while it runs (`/installtest.run`). After a restart in the middle it says which part it was in and why, the pump stays off until the brew switch has gone off, and the Maintenance question is not asked.
- The pressures are saved to the card before the valve clicks.
- One valve click (was 3 to 6), and up to 3 only if pressure is left (Skorch's idea: every click is a chance of a dip). In opvtest_15 to 18 one click took 12 bar to 0 in half a second.
- The steps are now: fill the tank, blind basket in, START then the brew switch (Skorch). START answers at once, right under the button: "Test started. Now turn the brew switch on, and leave it on".
- This does not cure the dip itself. The likely cause is the relay module being powered from the ESP32's 3.3 V pin (TODO item 40).
- Tested: 28/28 suites (new checks: a restart in each part, the brew switch still on, a valve that empties slowly), shot_vs_prototype 0 differences. ESP32 build 1,273,017 bytes (97%). On the machine: flashed, 2 web files byte-identical, idle at 30 C, no alerts. The page was looked at in a browser with made-up states.
- **Not tested: the rest of the new install test on a real machine** (the valve click, then the heater).
- Web files changed: `install.html`, `install_page.js`.

## V2.3.13 (2026-12-22) - flashed 2026-12-22

**The new install test, Maintenance built in, and a setting for the 3-way valve relay.** Screen V1.4.14. TODO item 39.
Part of the public V2.4.0 (comments in the code say V2.4.0). Includes the overnight tidy-up (docs/CLEANUP-NOTES.md).

- **New install test** (`install_test`, `/api/installtest`, `install.html`; NEW INSTALL on Tuning, Advanced). Pressure first, with cold water and a blind basket: 3 to 10 bar, one bar at a time, the pump at 150, 5 more power when a step takes over 10 s (190 at most). Then the valve: three clicks or more, and the boiler must read empty. Then the heater: 40, 60, 80, 90 C, within 2 C for 30 s. A pressure that stops at 8 bar or more is a warning (a 9 bar OPV). Every failure says what to check.
- It stops, back at 30 C, on STOP, the brew switch going off early, 11.5 bar, a leak, E3, E6, E7, 20 C past a target, 15 minutes on one temperature, or nobody watching for 5 minutes. START needs the boiler under 45 C, and selects Maintenance, so a power cut also comes back cool.
- **Maintenance is built in** (30 C, 11 bar, no stop weight), like Classic: always there, not on the card, not to edit or delete. A new machine, or one that has lost its settings, starts in it. A settings file with no profile in it still means Classic.
- **A shot in Maintenance asks first:** the pump waits, 5 short beeps, and the page and screen offer CANCEL SHOT or CONTINUE ANYWAY. Flush mode and the tests do not ask.
- **"3-way valve relay fitted"** (`valveRelay`, off on new installs; the commands `valveRelayOn` and `valveRelayOff`). Off: the relay is never driven, predicted weight stays off, and the OPV test is refused with the reason. **Upgrading with a relay fitted: switch it on** (done by itself if predicted weight was on), or shots no longer let the pressure go.
- Profiles are listed Maintenance, Classic, then alphabetical. The card files now include Blooming Espresso, Spring Lever and Turbo Shot. They, Classic and the templates are all at 90 C.
- Fixed: choosing a profile when the card could not be written kept the old profile's temperature (docs/CLEANUP-NOTES.md).
- Why: Skorch, 2026-12-22: a blind basket trips E2 in a normal shot, so a new builder had no safe way to check a machine.
- Tested: 28/28 suites (new: `install_test`, a simulated machine with leaks, a 9 bar OPV, a tired pump, no water, a dead relay, a stuck and a dead heater, bad PID values), shot_vs_prototype 0 differences. ESP32 build 1,271,961 bytes (97%). On the machine: flashed, 7 web files byte-identical, idle at 30 C in Maintenance, the relay on, no alerts. The pages were looked at in a browser with made-up readings.
- **Not tested: the new install test has never run on a real machine**, nor the Maintenance question. The heater limits (10 C over, 15 minutes) are guesses until a real run.
- Web files changed: `api.js`, `app.css`, `app.js`, `index.html`, `checks.html`; new `install.html`, `install_page.js`, `profiles/`.

## V2.3.12 (2026-12-21) - flashed 2026-12-21

**Predicted weight has one path: learning.** Screen V1.4.13. HANDOVER item 35.

- Switching predicted weight on for the first time switches learning on (LOG SHOTS, now called Learning). It cannot be switched off until 5 shots have a cup weight (new saved setting `predictLearned`). After that it can be switched on and off freely, for example to learn again with new beans.
- While learning, predicted weight does not stop the shot: the brew switch does, so the cup shows how far off the prediction was.
- No scale: after each learning shot the pop-up asks what was in the cup (it shows the prediction). A Bluetooth scale or the load cell weighs the shot itself: no question, a report instead ("load cell: 36.1 g in the cup, I predicted 33.0 g"), closed with OK.
- Every shot with a cup weight refits the numbers at once (no button). From 1 shot the fixed amount is fitted; from 4, the loss per second too. The trim goes back to 0.
- Removed: SAVE SHOT FIT, the "ask the cup weight" switch (asked whenever learning is on with no scale) and the half-way trim from each answer. The pump test is unchanged.
- `/api/status` `predictAsk` gains `learning`, `shots`, `need`, `done` and `report`. `/api/predict` replies with `offG`, `shots`, `need`, `done`; `{"skip":true}` also closes a report. `/api/flowtest` "log" off is refused (409) during the first learning; "saveShots" is gone; the page status gains `learn`.
- Why: Skorch, 2026-12-21: two ways to calibrate (the trim and SAVE SHOT FIT) were too confusing for a builder with only kitchen scales.
- Tested: 27/27 suites, shot_vs_prototype 0 differences; new checks for the first-learning rule, no stop while learning, the refit after each shot, the 5-shot unlock and the scale report. On the machine: flashed, the web files uploaded and checked, status shows learning on, 1 of 5. No shots pulled on it yet.
- Web files changed: `index.html`, `app.js`, `api.js`, `calibrate.html`, `calibrate_page.js`.

## V2.3.11 (2026-12-21) - flashed 2026-12-21

**LOG SHOTS stays on, the shots are kept through restarts, and the machine says why it last restarted.** Screen V1.4.12. HANDOVER item 32.

- LOG SHOTS is now a saved setting (`logShots`), so it stays on after a restart or an update.
- The last 30 logged shots are kept on the card in `/shots.json` (was 12, in memory only, lost at every restart) and reloaded at start-up. Shots pulled over several days all count towards SAVE SHOT FIT.
- The shot files `/shotlog_N.csv` go round 1 to 99, and the file 30 back is deleted, so the card keeps the same 30 shots.
- With no Bluetooth scale or load cell answering, switching LOG SHOTS on also switches "ask the cup weight" on. The cup question then comes after every logged shot with no scale, even with predicted weight off, and the answer is saved with that shot.
- The "ask the cup weight" switch on the Advanced page works when predicted weight or LOG SHOTS is on.
- New: `lastRestart` in `/api/status` (switched on, firmware restart, crashed, watchdog, brownout...), shown on the web page under the memory line.
- Why: Skorch: "people aren't going to pull 10 back to back shots". The restart record is for shot 1 on 2026-12-21, which ended in an unexplained restart.
- Tested: 27/27 suites, shot_vs_prototype 0 differences; new checks for the saved setting, the reload, the file numbering and the no-scale question. On the machine: flashed, LOG SHOTS on, `lastRestart` showed the update restart. No shots pulled on it yet.
- Web files changed: `app.js`, `calibrate.html`.

## V2.3.10 (2026-12-20) - flashed 2026-12-21

**Nine fixes from a code review of the predicted weight work.** HANDOVER item 31.

1. After a scale failed mid-shot and predicted weight took over, the cup question used the prediction without the scale's last weight, so the learning went the wrong way.
2. That hand-over early in a shot under-predicted (about 6 g too much in the cup).
3. Security: a file name ending in a dot (`config.json.`) got past the own-network block on the settings file, which holds the home Wi-Fi password. Names ending in a dot or space are now refused.
4. The E10 button said CONTINUE WITH PREDICT even with predicted weight off; continuing then had no weight stop at all.
5. SAVE on the Tuning pages sent back an old learnt trim, undoing what the cup answers had learnt.
6. A frozen main loop counted as pumping (the loop guard had already cut the pump), so a shot could stop early. Each pass now counts at most 1 s.
7. The pump test and the OPV check could both be armed, so a later brew-switch-on ran the other test.
8. A save of `predict.json` cut off by a power loss lost the calibration. It now falls back to `predict.tmp`, then `predict.bak`.
9. A typed cup weight could be saved against an older logged shot.

- Not fixed (Skorch to decide): in the OPV check, after the loop guard cuts the pump, the pump stays off for the rest of that run.
- Tested: 27/27 suites, shot_vs_prototype 0 differences. No new tests for these nine yet.
- Web files changed: `alerts.js`, `app.js`.

## V2.3.9 (2026-12-20) - flashed 2026-12-20

**Predicted weight made usable: off by default, with its calibration.** Screen V1.4.11. HANDOVER item 30.

- New setting `predictOn`, off by default. Switching it on shows a warning and turns "ask the cup weight" on. It needs the pressure release valve.
- The rule: held back = 14.6 g + 2.05 g for every second above 7 bar (fitted to Skorch's six logged shots), instead of a fixed 22 g.
- The calibration is kept in `/predict.json` on the card (Skorch's numbers built in as the fallback), so updates keep it.
- `flow_lab` is now permanent: the pump test, logged test shots with a fit, and back to the built-in numbers.
- The cup question now comes after every predicted shot once the brew switch goes off, and says what was predicted.
- A predicted-weight shot stops at the target itself (no drip offset: the prediction already counts the drips).
- `calibrate.html` replaces `flowtest.html` (deleted from the card); the Advanced page has the PREDICTED WEIGHT tile.
- Fault texts E10, H1, H3, H4 say "with predicted weight if it is switched on, otherwise no weight stop".
- Tested: 27/27 suites, shot_vs_prototype 0 differences. Website guide /predicted-weight.

## V2.3.8 (2026-12-20) - flashed 2026-12-20

**OPV check: RESET, a slower NOT SURE start, NOT SURE stops 6 s past the sensor's top.** Screen V1.4.9.

- Skorch's NOT SURE runs stopped 1 to 2 s after the sensor topped out, too soon to see the water. Now 190 to 3 bar then 150, and it stops 6 s after the sensor tops out.
- RESET clears everything and keeps the pump off until the brew switch goes off. Switching modes clears the last result. The page warns before START.
- Tested: 27/27 suites. Skorch checked it with the screen: "it looks great".

## V2.3.7 (2026-12-20) - flashed 2026-12-20

**OPV check: NOT SURE finds the OPV with a WATER tap; OPV at most 12 bar, nothing past 14 bar.**

- NOT SURE climbs until WATER is tapped; the OPV is the reading 0.5 s before the tap. No tap: stops at 14 bar predicted.
- The page lists numbered steps, top to bottom.
- Tested: 27/27 suites.

## V2.3.6 (2026-12-20) - flashed 2026-12-20

**Post-installation checks page and the OPV check.** HANDOVER item 29.

- The OPV test moves out of the temporary flow test into its own module `opv_check` (`/api/opvcheck`, `opv.html`, `checks.html`).
- START flushes the OPV pipe (255 for 5 s), releases the pressure, climbs to 1 bar past the OPV, beeps twice and asks whether water came out. A second run 1 bar further after "no water".
- Tested: 27/27 suites (new suite `opv_check`).

## V2.3.2 to V2.3.5 (2026-12-20)

**The OPV test on the flow test page, tuned on Skorch's bench.** HANDOVER item 28.

- V2.3.2: blind basket, one pump power, pressure logged 20 times a second, saved as `opvtest_N.csv`.
- V2.3.3: pumps 10 s past the sensor's top; no E2 while an OPV test runs (back on when the brew switch goes off).
- V2.3.4: 190 until 10 bar, then the chosen power; the page carries the line on past 12 bar.
- V2.3.5: default power 150 (140 and 145 could not hold 10 bar). Built, not flashed.

## V2.3.1 (2026-12-18) - flashed 2026-12-18

**The overnight audit's fixes, Skorch's safety decisions, and the measured flow table.** HANDOVER items 25 and 26; REVIEW_REPORT.md.

- Safety fixes from the audit: a thermocouple reading of exactly 0.0 C is treated as no reading (it ran the heater flat out); heater off while a file uploads; the flow test keeps its first zero; E8 no longer comes after the flow test is done.
- Loop guard (S1): if the main loop freezes for 1 s, the heater and pump are switched off until it carries on. No restart.
- Own network (S3): the home Wi-Fi password and the settings files are hidden there. S2: the web page warns that its password is the public default.
- Moving the cup mid-shot no longer stops the shot or turns the weight stop off.
- The predicted weight flow table measured on Skorch's machine (2.33 g/s at power 120 up to 8.35 g/s at 255).
- ArduinoJson 7 style of call (0 warnings).
- Tested: 26/26 suites.

## V2.3.0 (2026-12-11) - flashed 2026-12-18

**Development start: predicted weight, a weight on/off switch, the flow test.** Screen V1.4.0.

- `predict`: estimates the cup weight from pump power, time and pressure (off until measured).
- Weight tile ON/OFF switch (`weightOn`); the cup-weight question and trim.
- A temporary flow test (pump power sweep into a jug on the load cell) and shot logging.
- Files page in the new look; themes removed.

## V2.2.1 and earlier

Public releases: see the GitHub Releases page and the tags `v2.2.1`, `v2.1.2`, `v2.1.1`, `v2.0-first-good-shot`.
