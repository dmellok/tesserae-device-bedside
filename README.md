# tesserae-device-bedside

Firmware for the **Bedside Dashboard** (client project, Jorgo): a Pimoroni
**Pico Plus 2 W** (RP2350B, 16 MB flash, 8 MB PSRAM) driving a Waveshare
**10.3" e-Paper HAT** (IT8951 controller, ED103TC2 glass, 1872x1404, 16 greys)
through the Hard Stuff "Pico to Pi HAT" adapter, pulling its dashboard from a
self-hosted **[Tesserae](https://github.com/dmellok/tesserae)** server.

Status, 29 October 2026 (evening): **first light, and the UI from the
mock-up.** The panel paints at -1.48 V, PSRAM, the encoder and the NeoKey all
answer, WiFi joins, the device pairs with the server, and the dashboards
built after the proposal's interactive mock-up are on the glass (1.3 MB
fetched in ~1 s, painted in ~1.4 s). The device draws the mock-up's top bar,
menu sheet, local pages and alarm screen itself; keys toggle state with a
0.25 s partial update and the knob sets the volume.

The panel bring-up from
[ed103tc2-pico-driver](https://github.com/dmellok/ed103tc2-pico-driver) is
carried over whole (pin map, 12.5 MHz PIO SPI, DMA streaming, GC16/A2 partial
updates, menu overlay, bench web UI), VCOM is set to the panel's label value
(**-1.48 V**), the Tesserae client is in (zero-touch pairing, ETag-gated frame
polling, 1.3 MB frames straight into PSRAM, heartbeat, button events), and the
knob and the four keys are driven over I2C with every input remappable from
the web page. Audio, battery sensing and MQTT follow (see
[HANDOVER.md](HANDOVER.md) for the plan and the bench facts).

## How it works

```
 Tesserae server ──(REST, http)──► Pico Plus 2 W ──(PIO SPI 3.75 MHz)──► IT8951 ──► 10.3" glass
   renders the dashboard,            PSRAM frame buffer 1,314,144 B
   dithers to 16 greys,              + menu / banner overlays (row generator)
   packs 4 bpp (esp32_gray_bin)      + bench web UI on port 80
```

- **Thin client.** The server renders and dithers; the device downloads the
  packed 4 bpp frame and streams it to the controller. No decode on the Pico.
- **Always on.** Mains powered (PowerBoost load-sharing), so the firmware uses
  the protocol's always-on variant: poll `/frame` every `awake_poll_s`, repaint
  only on a `200`, never deep sleep. A `304` costs one small request.
- **Overlays without a frame buffer.** Everything on the glass comes from one
  row generator: dashboard (or test card), then the status banner, then the
  menu. Partial updates slice rectangles out of it (A2 ≈ 0.2 s per menu move).
- **Pairing without typing.** The device announces itself; the admin clicks
  Register once in Settings → Devices; the token arrives on the next announce
  and is kept in flash. A re-flash re-pairs by MAC with no click.

The protocol as used here is written up in [docs/tesserae.md](docs/tesserae.md).

![How the code is put together](docs/architecture.png)

*One box per module family, arrows follow the data (source: [docs/architecture.html](docs/architecture.html), rendered with headless Chrome at 2x). The file table below says what each module does.*

## Build and flash

Needs [PlatformIO](https://platformio.org/) (the `maxgerhardt` RP2350 platform
fork and the Pico SDK are fetched on first build).

```sh
cp include/secrets.h.example include/secrets.h      # WiFi, server URL, device id
pio run                                              # .pio/build/pimoroni_pico_plus_2w/firmware.uf2
tools/flash.sh [log seconds]                         # hands-free: 1200-baud reset, copy UF2, tail the log
pio device monitor                                   # 115200, DTR asserted
```

`tools/flash.sh` builds, resets the board into BOOTSEL over the USB CDC port,
copies the UF2 to `/Volumes/RP2350` and tails the serial log. If the board
drops off USB during the reset (it happens; the handover saw it too) it needs
a physical replug: hold BOOTSEL while plugging in and the script's wait for
the volume picks it up.

`secrets.h` is a **first-boot seed**: its values are written into a flash
config sector and can be changed later from the web UI without a rebuild
(the server URL, device id, display name, pairing code, WiFi for the next
boot). Everything else is a build flag; the list is at the top of
[platformio.ini](platformio.ini). The important one is already set:

```
-DEPD_VCOM_MV=1450     ; "-1.45V" on the installed panel's FPC label
```

## First run

1. Boot. The panel does an INIT clear and shows the test card. **Check by
   eye that the black square is top-left**; if it is top-right, tick *Mirror*
   in the web UI (saved to flash) or build with `-DEPD_MIRROR_H=0`.
2. The banner at the bottom-left shows the web UI address and what the device
   is waiting for (`register bedside in Tesserae`, `bind a dashboard`, ...).
3. In Tesserae, Settings → Devices → **Discovered** → Register. The device
   announces itself as the server's Seeed reTerminal E1003 kind (same glass,
   same controller, same 16-grey frame; see docs/tesserae.md for why and for
   the bedside catalog entry). On the card set *Stay awake* on with a 10 to
   15 s awake poll, bind a 1872x1404 dashboard, Send. Within one poll the
   dashboard replaces the test card and the banner disappears. If the banner
   says *bad frame from server*, the device was registered under a kind or
   panel that does not match: delete it in Settings → Devices and let it
   re-pair.
   On a fresh device (or after *Reset everything*) the panel opens
   **first-run setup** as soon as it has joined WiFi: Tesserae pairing (live
   status), time zone / 12-24 h / weather location, night mode, a first alarm,
   and Home Assistant, then a summary. The phone app at `http://<device ip>/`
   shows the same step as a sheet over the app; either one moves both on
   (`/api/cmd?set=wiz|<step>`, `-1` to finish; `ui.wiz` in `/api/state`).
   A device that is already paired skips it. *Settings → Device → Run setup
   again* on the panel, or *Device → Wi-Fi → Run setup again* in the app,
   starts it again. The steps are `src/ui_wizard.c`.
4. Open `http://<device ip>/` for the room controls, the Tesserae state
   (paired, ETag, poll cadence, server local time), the tunables, and a
   Console tab with the live serial log and the serial commands.

## The UI

The click-wheel design, after the iPod (mock-up linked in HANDOVER.md). Text is
Albert Sans and icons are Phosphor Bold, both 4-bit bitmaps generated by
`tools/gen_font.py`. The knob means one thing everywhere; the keys follow the
page, and the top bar labels each key for the screen that is showing:

Settings > Display > Theme (or Theme in the web app's Home screen card)
changes how the panel's own pages look. **Standard** is as above. **System 7**
is black and white on a 3 px grid with pixel fonts and icons, windows with
title bars, check boxes, scroll bars and dialogs. **Terminal** is white on
black in a fixed-width face, a prompt before each title. **Blueprint** is line
work: condensed small capitals, a title block with a cell per key, the
highlighted row hatched like a section, the preview on a dotted grid.
**Instrument** is the standard type on a light grey ground, with the lists,
tiles and keys as white rounded panels; its ground is grey, which the fast
two-level updates cannot paint, so its menus always update at full quality
(a little slower per step). The pages, their layout and what the keys do are
the same in all of them; see `src/ui_theme.c`. The System 7 theme
also has the panel's own face (`tools/sys7/faces32.txt`): happy on the boot
and update screens ("Welcome to Bedside.") and when setup finishes, sad when
the saved WiFi can't be joined (on a black desktop) or the battery is low,
and asleep when night mode goes on.

A system error (a hard fault, or an SDK `panic()`) restarts the panel instead
of freezing it, and the next start says so (`src/crash.c`): in the System 7
theme with its own bomb dialog, an alarm clock with a lit fuse, "Sorry, a
system error occurred.", where it happened, and an OK button that any key or
the knob presses (it goes by itself after 10 minutes); in the standard theme
with a card. A failed update uses the same dialog. `crash=test` on the command
interface restarts the panel as after an error; `crash=fault` takes a real one.

A freeze is handled the same way. A watchdog (`src/crash.c`) restarts the panel
when the main loop has not turned for three minutes, or within 8 seconds when
even the interrupts have stopped, and the dialog says where it was ("froze in
server at 1001A2F4"). The log is kept through a restart: it lives in PSRAM and
carries on where the last run stopped, so the web app's Console shows what led
up to it. After a fault, a freeze or a watchdog restart, the last ~32 KB of
log from before it is also copied to flash (`/api/crashlog`, and a button on
the Console tab), where it stays through power cuts and updates until the next
one. Every ten minutes a `health:` line records memory, WiFi signal and battery
voltage. `crash=hang` and `crash=dead` freeze the panel on purpose to try the
watchdog; `crash=save` writes the saved log now.

The key lights shine through the panel from behind, and the loading lights use
that: while a page you asked for is on its way (a key press going to the
server, its frame coming back, the glass changing page or repainting whole)
the keys animate, so a screen that has not changed yet is not taken for a
frozen one. Settings > Keys and knob > Key lights > Loading lights picks the
effect (Scanner, Chase, Breathe, Twinkle, Wave, or Off) and Loading colour the
colour (the keys' own, one of the palette, or Rainbow), and Loading brightness
how bright (Soft, Medium or Bright, whatever the key lights are set to); all are
in the web app under Lights and clock, and choosing one plays it for a few
seconds. The effects are slow and fade in and out. Out of the box the key lights
and the knob's ring are off, so the loading lights are the only light there is. The
minute's clock, background polls and clean-up refreshes leave the keys alone.

Settings > Speaker > Knob click (off by default) ticks quietly from the speaker
for each step of the knob, whatever the volume. The Software page shows the highlighted release's notes
beside the list, and an update's card has a progress bar; each download is
tried four times before the update is given up.


| Control | Does |
| --- | --- |
| Knob turn | scroll a list, or move a value; on the dashboard, the volume |
| Knob press | choose (the wheel's centre button) |
| Knob hold | back, the same as MENU |
| Keys 1 to 3, on the dashboard | their bindings: rain, lights and A/C by default; holds change dashboard and night mode |
| Keys 1 to 3, in a list or a choice | up, down, select |
| Keys 1 to 3, on a slider | less, more, done |
| Key 4 MENU (orange) | the menu, then back one level; hold to go straight home |
| Alarm ringing | a knob press or hold, or the orange key, stops it; keys 1 to 3 or a turn snooze |
| Skip next alarm | Alarms > Skip next alarm (or a key bound to it, or the web app): the next ring is passed over once and the alarm stays on |

Screens: the server dashboard between a top bar (title, key icons) and a status
bar (volume, and on the dashboard what is playing, lights, A/C, alarm); a split
list (rows left, the highlighted row large on the right) for Menu, Rain,
Lights, A/C, Alarm and Settings; a value screen with a scrubber; a choice list
with a check on the current option. The line under the preview says what the
row does; toggles draw a switch; there are no Back rows (MENU and a knob hold
are Back); Settings › Display has a Large text option. Screen changes use the
full-quality GC16 refresh; moves within a screen use GL16, one refresh each.

## Controls

Hardware on the Qw/ST connector (I2C0, GP4 SDA / GP5 SCL), polled every 15 ms,
hot-pluggable:

| Part | Address | What |
| --- | --- | --- |
| Adafruit I2C QT Rotary Encoder (#5880) | 0x36 | detented knob, push button (seesaw pin 24), one NeoPixel ring light |
| Adafruit NeoKey 1x4 QT (#4980) | 0x30 | four MX key sockets (seesaw pins 4..7), four NeoPixel backlights |

**The dashboard keys are remappable.** Keys 1 to 3 on the dashboard (press
and hold) and the BOOT button run one action each, chosen on the web page's
Buttons page or on the device's Keys page, and saved to flash. Inside the
menus the same keys navigate (up, down, select; less, more, done on a slider)
and the top bar labels them. The knob and
the orange key are fixed by the interface. The actions: the toggles and page openers above, menu /
select / back, volume, refresh, night lights, backlight, re-pair, the panel
housekeeping, or *Server button name*, a button wake the server's
**Controls** map turns into a page, a rotation step or a Home Assistant
action. A key with no hold action fires on the way down; one with a hold
action fires on release unless the hold fired first (600 ms). Backlights:
warm white with one orange key by day, dim red at night.

**Web page** (`http://<device ip>/`): Room (sound, lights, A/C, the dashboard
picker), Alarms, **Console** (the device's log, the last 16 KB, polled from
`GET /api/log?from=<pos>`; typed text runs through the same handler as the USB
serial port via `/api/cmd?serial=<text>`, and `enter=1` is a knob press), and
Device (keymap, home screen, Tesserae pairing and status, panel tuning, WiFi).
The old Remote tab (glass preview and virtual controller) is gone;
`GET /frame?s=N` still serves the preview for tools.

| Other input | Action |
| --- | --- |
| Serial | `m` menu, `j`/`k` turn the knob, Enter press, `q`/Esc hold, `1`-`4` press key, `f` fetch now, `t` test card, `g` dashboard, `c`/`w` clear, `v1480` set VCOM, `V` read VCOM, `i` re-init, `z` sleep, `e` enhance driving, `d` pin discovery, `p` pairing status, `?` help |
| Web `/api/cmd?k=v` | `knob=cw\|ccw\|press\|hold`, `key=1-4`, `keyhold=1-4`, `page=<menu\|dash\|ac\|lights\|sound\|alarm\|weather\|status\|keys\|home>`, `scenario=<prewake\|ring\|stop\|power\|mains>`, `action=<spec>`, `bind=<input>\|<spec>`, `label=<1-4>\|<text>`, `backlight=0-255`, `night=0/1`, plus `server=`, `device=`, `name=`, `kind=`, `pair=`, `forget`, `fetch`, `button=<name>`, `wifi=ssid\|pass`, `reboot` and the panel commands |

## Layout

| Path | What |
| --- | --- |
| `src/epd_io.c`, `include/epd_io.h` | PIO SPI (integer divider), CS/RST/HRDY, DMA write with RX drain; adapter pin map |
| `src/it8951.c`, `include/it8951.h` | IT8951 init with pin probing and speed fallbacks, VCOM, mirror, full/partial paints from a row generator, sleep |
| `src/psram.c` | QMI PSRAM bring-up (frame buffer at `PSRAM_XIP_BASE`, preview at +4 MB) |
| `src/net_rest.c`, `include/net_rest.h` | Tesserae v1 REST client on raw lwIP TCP: discover/register/frame/status, streaming download, Date-header clock |
| `src/http_chunked.c`, `include/http_chunked.h` | HTTP/1.1 chunked-transfer decoder used by `net_rest.c` (GitHub answers chunked now and then), host-tested |
| `src/tesserae.c`, `include/tesserae.h` | pairing state machine and the always-on poll/paint/heartbeat cycle; button event queue |
| `src/config.c`, `include/config.h` | flash config sector (WiFi, server, id, token, pairing code, ETag, button counter, mirror, bindings, key labels, backlight) |
| `src/rainsynth.c`, `include/rainsynth.h` | Procedural sleep sounds (rain, ocean, noise) with thunder, surfaces, wind and tone controls, plain C. `tools/render_rain.c` renders it on a Mac to audition and level-check it. |
| `src/radio.c`, `include/radio.h`, `src/icy.c`, `src/pcm_resample.c`, `src/vendor/minimp3.h` | Internet radio: an Icecast / SHOUTcast MP3 stream (HTTP or HTTPS) received on core 0 into a PSRAM ring, decoded with minimp3 (public domain) into 8 s of mono 22.05 kHz PCM, pulled by the sound engine on core 1 as the *Radio* sleep sound, so the speaker tuning, sleep timer and dawn chorus apply. ICY metadata gives the station and what's playing. Seven presets in flash blob slot 6, edited in the web app, and every SomaFM channel (`src/soma.c`: a compiled-in snapshot, then the live list from SomaFM's API) in the panel's **Radio** menu and the web Station picker. HLS / AAC-only stations are not supported. |
| `src/birds.c`, `include/birds.h`, `assets/birds/` | Dawn chorus from real recordings of six Australian birds plus four synthesised ones, arranged live (clip, timing, pitch, distance, reverb). `tools/make_bird_clips.py` cuts the clips from the Commons sources; `scripts/build_birds.py` packs them as 8-bit mu-law (1.7 MB) into flash at build time. Credits in NOTICES.md. |
| `src/ha.c`, `include/ha.h` | Home Assistant over MQTT with discovery: 78 entities (sleep sounds, rain and thunder, dawn chorus and each bird, four alarm slots, lights and A/C, night mode, key lights, dashboard, buttons, diagnostics, an Events entity). Broker set in the web app's Device tab. Uses lwIP's MQTT client via `src/vendor/lwip_mqtt.c`. |
| `src/live.c`, `include/live.h`, `docs/live-dashboard.md` | The Live dashboard's values: one MQTT source per tile (an HA entity via Statestream, a topic, or `bedside/live/<tile>`), the bedroom trend, sunrise. The page itself is `build_live()` in `src/local.c`. |
| `src/audio.c`, `include/audio.h`, `src/spk_dsp.c` | Runs the synth from a timer interrupt on core 1 into a sample ring; the speaker (MAX98357A over PIO I2S, two 93 ms DMA buffers so a flash write never cuts the sound) plays it through the tone stage in `spk_dsp.c` (low cut, a five-band equaliser at 80 Hz to 7 kHz with six presets, a soften low-pass, level trim, peak limiter; Settings > Speaker, or the web app's Speaker page). `GET /audio` streams the ring as raw s16le mono PCM at 22.05 kHz for the web app's Listen button. |
| `src/painter.c`, `include/painter.h` | Panel driver on core 1: one paint job at a time from a snapshot, so core 0 stays responsive. Flash writes park it via multicore lockout (see HANDOVER). |
| `src/net.c`, `include/net.h` | WiFi join + raw-lwIP HTTP server (`/`, `/api/state`, `/api/cmd`, `/frame?s=N`) |
| `www/app.src.html`, `www/desktop.src.html`, `www/icons.js` | The web app, twice: the phone layout (Room, Alarms, Console, Device) and a desktop layout (sidebar pages: Overview with the panel preview, Sound, Speaker with the response curve, Alarms, Display, Device, Console) served at `/desktop`, which wide screens are sent to. The controls exist once, in `app.src.html` (marked `<!--part:name-->`); `desktop.src.html` places them (`<!--@name-->`) and shares the script and stylesheet. `scripts/build_www.py` assembles both and inlines the Phosphor icons before every build; edit the `.src` files, never `index.html` / `desktop.html`. |
| `src/seesaw.c`, `include/seesaw.h` | Adafruit seesaw register access on I2C0 (GPIO, encoder, NeoPixel) |
| `src/inputs.c`, `include/inputs.h` | encoder + NeoKey polling, debounce, press/hold events, backlights and night palette, hot-plug |
| `src/ui_*.c`, `include/local.h`, `include/ui_internal.h` | the device-drawn UI, one module per concern: `ui_core.c` (state, option tables, dirty regions, rebuild, repaint regions, ticks), `ui_draw.c` (the draw list and row rendering), `ui_menu.c` (the click-wheel menus: tree, row model, top bar, navigation, every input), `ui_live.c` (the Live dashboard, status bar, date, clock), `ui_overlay.c` (the home-screen overlay, toasts, the update card), `ui_alarm.c` (alarm clock, dawn chorus, sleep timer), `ui_api.c` (web-app direct control, HA views, settings persistence, power, state JSON). `local.h` is the public API; `ui_internal.h` is what the modules share |
| `src/draw.c`, `src/fonts/*.c`, `include/bfont.h` | per-row drawing primitives and the anti-aliased Albert Sans bitmap fonts (30/34/46/60/72/96 px text, 180/214/270 px numerals; Phosphor icons at 34/40/46/170 px) generated by `tools/gen_font.py` |
| `src/ui_theme.c`, `src/fonts/sys7.c`, `tools/gen_sys7.py`, `tools/sys7/*.txt` | the themes: the font table every page draws from, and the System 7 theme's windows and controls. Its two pixel faces (12 px bold, 9 px small) and 16 px icons and 32 px faces are drawn as text in `tools/sys7/`; `python3 tools/gen_sys7.py` turns them into `sys7.c` (`--sheet out.png` for a specimen). An icon added to `gen_font.py`'s set needs one in `tools/sys7/icons16.txt` too. |
| `src/menu.c`, `src/vendor/font24.c` | the bottom-left status banner (Font24) |
| `src/patterns.c`, `src/sample_card.bin` | test patterns and the embedded test card |
| `src/main.c` | bindings, commands, content/overlay composition, state JSON, main loop |
| `tools/` | `flash.sh` (build + hands-free flash + log; asks the device for the bootloader over WiFi first), `gen_font.py` (TTF → 4-bit bitmap font), `gen_sample.py` (test card), `png2frame.py` (PNG → packed 4 bpp frame) |
| `tesserae/hardware/waveshare_103_it8951_pico.json` | hardware catalog entry for the server (optional; see docs/tesserae.md) |
| `docs/tesserae.md` | the protocol digest |
| `docs/wiring-guide.html`, `docs/gpio-pinout.html`, `docs/amp-battery-wiring.html`, `docs/power-amp-board.html` | wiring: the controls, the pin map, the amp and battery to the Pi header, and the soldered power and amp board with its meter points |

## Hardware facts (verified on the bench)

Adapter pin map (the vendor PDF is wrong; found by the firmware's pin discovery):
SCK GP10, MOSI GP11, **MISO GP12**, CS GP8, RST GP17, **HRDY GP1**. HRDY stays
low ~820 ms after reset. The production build requests 4 MHz SPI (3.75 MHz
actual with the integer PIO divider); 18.75 MHz corrupts reads. Full-frame
GC16: ~2.8 s stream + ~0.76 s refresh at that clock. A2 partial of the menu
box: ~0.2 s + ~0.2 s at the original 12.5 MHz bench clock. Controller reports LUT `M841_TFA5210`, image buffer
`0x00119F00`. Details and timings in [HANDOVER.md](HANDOVER.md).

## Known limitations

- Requests are synchronous: a poll blocks the main loop for up to a few
  seconds (frame download ≈ 1 to 3 s). The knob and keys are not serviced in
  that window (the encoder's delta register still accumulates detents, so
  turns are not lost, only delayed). Move the client to core 1 or make it
  event driven.
- The APDS-9960 gesture sensor was dropped from the build (1 Nov 2026).
- Weather on the device's own Weather page is sample data.
- Nothing is published over MQTT yet; the alarm does not actually fire.
- Plain `http://` only. The server must be reachable by IP or a name the
  LAN's DNS resolves; `.local` names do not.
- `power_plugged` is reported `true` unconditionally and no battery voltage
  is sent until the PowerBoost sense lines are wired.
- No `overlay`/patch or deck-cache capabilities are advertised; every change
  is a full GC16 repaint. Fine at the bedside cadence; revisit with the
  server-drawn key labels.

## Licence

AGPL-3.0-or-later. Third-party components and ported code are listed in
[NOTICES.md](NOTICES.md).

## Releases

`.github/workflows/build.yml` builds every push and pull request (the image is a
workflow artifact). To publish a release, push a version tag:

```sh
git tag v0.2.0 && git push origin v0.2.0
```

`release.yml` then builds with that version (the panel reports it as its
firmware version) and attaches `bedside-<version>.uf2` (USB install),
`bedside-<version>.bin` with its `.sha256`, and `manifest.json` (version, file,
size, sha256) for the over-the-air update check. CI builds never include
`include/secrets.h`, so an update can't overwrite the panel's stored WiFi or
server settings.

## Over-the-air updates

The panel installs releases from this repo's GitHub releases, over HTTPS
(mbedTLS, certificates checked against `src/tls_roots.c`):

- **Settings > Device > Software** on the panel, or **Device > Software** in the
  web app: the installed version, *Check GitHub*, the latest 10 releases (any
  can be installed, older ones too), and *Auto-update overnight* (03:10, the
  newest stable release if it is newer, never within 90 minutes of an alarm).
- How: the flash holds two firmware slots (A/B, `tools/pt.json`). An update
  downloads into the spare slot in 1 MB ranges, is checked against the
  release's `manifest.json` SHA-256 by reading the slot back, and the panel
  restarts into it *on trial*. If the new firmware doesn't start properly, the
  boot ROM goes back to the old one. Once it commits, the old slot is cleared.
- **One-time setup** for a panel flashed before this: `tools/partition.sh`
  (writes the partition table over USB; settings survive). After that
  `tools/flash.sh` loads with picotool.

## WiFi setup

With no WiFi saved, when the saved network can't be joined (then for 5
minutes, after which it tries again), or from **Settings > Device > Wi-Fi
setup**, the panel opens its own network, **Bedside-setup-xxxx**, and shows how
to connect. A phone that joins it gets the setup page by itself (or open
`http://192.168.4.1`): pick the WiFi, enter the password and the Tesserae
server, and the panel restarts onto your network.

## Home Assistant: a token, and choosing entities

`src/hapi.c` talks to Home Assistant's own API with a long-lived access token
(web app: **Home Assistant**, or Device > Home Assistant on a phone). With it
the web app lists Home Assistant's entities in a picker (`GET
/api/ha/entities?d=light,switch`, which the panel answers by asking Home
Assistant), the Live page's rows read the entities picked for them, and the
panel's Lights and A/C switch one or more lights and a climate entity directly
and follow them (one `POST /api/template` every 10 s; service calls for the
changes). Settings arrive as command `hapi`, `<field>|<value>` (`url`, `token`,
`lights`, `ac`, `weather`, `cal`, `ct`, `fan`) and live in flash blob slot 7.
`docs/live-dashboard.md` has the tiles. MQTT stays as it was: it is what makes
the panel a device in Home Assistant.

## Home Assistant: linking the lights and A/C over MQTT

This is the way without a token. Use one or the other.

The Lights and A/C entities the panel announces are its own state, not the
room's. Two automations in Home Assistant link them to a real light and a real
climate entity, both ways, and the web app writes them: **Device > Home
Assistant > Link your lights and A/C** (also the last part of first-run setup's
Home Assistant step). Type the entity ids, copy each automation, paste it into
Home Assistant's YAML editor. `docs/user-guide.md` has the steps as the client
reads them.

- **Panel to room**: the panel publishes `<base>/room/lights`
  (`{"on":1,"bright":50,"colour":0}`) and `<base>/room/ac`
  (`{"mode":3,"sp":22.0,"fan":0}`) when one changes (`ha_poll()` in
  `src/ha.c`). Not retained, sent once the change has stood for 0.4 s, and
  never for the values the panel has when it connects, so a restart does not
  switch the room. `<base>/state` cannot be used for this: it is republished
  for any change, and would undo a change made in the room.
- **Room to panel**: the automation publishes to `<base>/set/bright`,
  `lights_on`, `ac_mode`, `setpoint` and `fan` once the entity has been still
  for 2 s, and when the panel comes online (`<base>/status`).
- The generators are `halLightsYaml()` and `halAcYaml()` in `www/app.src.html`.
  The entity ids are kept in the browser (`localStorage`), not on the panel.
- The Live card lists a `mqtt_statestream` block for the entity ids typed into
  its tiles.

## Picking a dashboard

With Tesserae 0.498 or later, **Menu > Dashboard** (and the Room tab in the web
app) lists *Live* plus every dashboard bound to this panel (`frames.json`,
fetched when the menu opens). Picking one shows it now without moving the
server's rotation; the next poll carries on with the schedule.

## Files on the panel

**Device > Files** in the web app keeps files in the flash after the two
firmware slots (about 4 MB, `src/store.c`), so updates never touch them and
OTA downloads stay small. Add one with the button or by dropping it on the
card. Sounds (MP3, WAV, M4A, ...) are converted in the browser by default to
22 kHz mono IMA ADPCM (`.adp`, about 0.66 MB a minute; format in
`include/store.h`), levelled, with the last 2 s blended into the start so the
file loops without a seam. The play button decodes it back in the browser.

API: `GET /api/files`; `GET /api/file?name=`; `POST /api/file?name=&off=&total=`
with up to 64 KB of body per chunk, in order, 4 KB aligned;
`POST /api/file?name=&delete=1`.

## Speaker and battery backup

Wired as in `docs/wiring-guide.html`, with the header pins in
`docs/amp-battery-wiring.html` and the soldered board (hole by hole, with meter
points) in `docs/power-amp-board.html`; each has a switch in **Settings > Device**
on the panel and in the web app's **Hardware** card, and in Home Assistant.

- **Speaker** (MAX98357A): I2S from PIO on GP18 (BCLK), GP19 (LRCLK), GP21
  (data); GP16 holds the amp in shutdown whenever nothing is playing (plus 3 s
  so fades finish). The web stream keeps working alongside it.
- **Battery backup** (PowerBoost 1000C): battery on GP26, USB-C input on GP27,
  LBO on GP28, each through a 100 k / 100 k divider. Off by default: unwired
  ADC pins float. On: the strip shows the battery when mains drops, toasts on
  the change, and HA gets a Battery sensor and a Mains power binary sensor.

Sleep sounds gained **Wind** and **Recording** (loops a sound file from Device >
Files; thunder and the sleep timer work over it as over rain).

## Tests

`make -C tests` builds and runs the host tests (plain C, no Pico SDK): the
alarm decisions (`src/alarm_sched.c`), the file store on a simulated flash
chip, recording playback and level limits in the sound engine, SHA-256 and
release version ordering. GitHub runs them on every push before the firmware
build. On this Mac the Makefile picks the MacOSX26 SDK (the 27 one won't link
host code).

## Simulator

`make -C sim run` builds the firmware for macOS and runs it, with the panel,
keys, knob, clock and log at `http://localhost:8080/sim` and the phone app at
`/`. The application code is unchanged; only the hardware underneath is
simulated. Use it to try UI changes without flashing, or to load a user's
settings. See [sim/README.md](sim/README.md) for what it covers and what it
doesn't.

## Menus: quick moves and turn counts

- **Quick menu moves** (Settings > Keys and knob > Menus; web app Buttons page; on by
  default): a knob step repaints the rows that changed and the preview on the
  right, in the panel's two-level mode (about 1.3 s). Everything the menus
  draw is black and white, so nothing is left to settle. Off: every step is a
  full-quality paint (about 1.5 s).
- **Turn counts** (same places; on by default): beside each row, the knob
  turns to reach it from the highlighted one; + is clockwise.
- Opening or closing a menu repaints the content area in one pass without the
  INIT clear (no flash), about 1.8 s.
