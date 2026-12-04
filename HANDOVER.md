# Handover: from the bench driver to the bedside device firmware

*29 October 2026. Written for whoever works on `tesserae-device-bedside`: the
device firmware for the Bedside Dashboard proposal (Jorgo). This note records
what the bench project proved on real hardware, what was lifted from it, and
what the proposal still needs. It is deliberately specific about pins, timings
and gotchas so none of today's discovery has to be repeated.*

> **Update, 29 October 2026 (evening).** This repo now exists as a working
> tree: the bench driver was copied in whole, VCOM is set from the label
> (**-1.48 V**, `-DEPD_VCOM_MV=1480`), the Tesserae client (Phase 2's "pulls a
> first dashboard") and the knob/keys (Phase 2) are implemented, and the
> **first flash ran on the panel**: VCOM read back 1480 mV, INIT clear and test
> card painted (orientation not yet confirmed by eye), PSRAM 8 MB, rotary
> encoder (0x36) and NeoKey (0x30) both answered with seesaw id 0x55 (SAMD09),
> WiFi joined, discover → Register → token → polling all worked. What did
> not: the device was registered under bare `esp32_client`, which gave it an
> 800x480 Spectra 6 panel on the server and 192,000-byte colour frames; the
> firmware refused them ("frame size wrong"). Fix: the kind now defaults to
> `seeed_reterminal_e1003` (same glass, panel fixed by the server's catalog);
> after a reflash the server re-provisioned the device at 1872x1404 gray_16
> on the next discover. **First dashboard frame painted at 15:43**: a
> 1,314,144-byte `esp32_gray_bin` frame downloaded in ~1 s, streamed in
> 846 ms, GC16 in 532 ms, ETag held, subsequent polls 304. Test page
> "Bedside (first light)" (page `cfbdd5120985`, bound to `bedside`) carries a
> clock and a 16-step grey ramp for judging greys at -1.48 V. Kayden then
> confirmed by eye that it all works. **Later that evening:** the UI from the
> proposal's mock-up was built on both sides: server pages "Bedside"
> (`34e7775087ac`, live Open-Meteo weather for Carlton) and "Bedside ·
> Tomorrow" (`14a3610dc061`) in rotation `bedside_pages`, Albert Sans cached
> on the server; and `src/ui_*.c` on the device (top bar with date / chips /
> key labels, menu sheet, Dashboards picker, AC / Lights / Sound / Alarm /
> Weather / Status / Keys pages, volume bar, wake-up note, alarm screen) with
> the mock-up's knob and key grammar. Verified on the glass: key toggles
> repaint the 150 px top bar in ~0.24 s (A2), the menu sheet opens with a
> full GC16 (~1.4 s), the volume bar repaints in ~0.6 s. Local state is
> sample data and MQTT publishes are log lines until Phase 3. After Kayden's
> review: text moved from scaled Font24 to anti-aliased Albert Sans bitmaps
> (`tools/gen_font.py`, `src/fonts/`, ~500 KB in flash) so the key labels are
> one size (34 px) and the pages read like the mock-up; and inputs are
> coalesced in `src/paint.c` (a burst of detents or presses updates the state and
> paints once) so refreshes no longer bank up.
>
> **UI, final direction (29 Oct, night).** After several rejected concepts
> (radial menu, key tabs, live tiles), Kayden picked "Bedside pages":
> https://claude.ai/artifact/FfJVR3WbBC3776iGZm2pof . Knob = volume, press =
> list menu on the right, pages full width with labelled quick keys, orange =
> Menu / Back / Stop, and a dedicated status bar along the bottom with the
> volume. Phosphor Bold icons (bitmaps in `src/fonts/icon34.c`, `icon46.c`,
> codes in `include/icons.h`). Implemented in `src/ui_*.c`; the server pages
> now leave 150 px at the top and 130 px at the bottom for the device's bars.
> The 1200-baud reset stopped working on the board that evening (picotool's
> reset too); `tools/flash.sh` now asks the firmware for the bootloader over
> WiFi first (`/api/cmd?bootsel`), so only the first flash of that build
> needs BOOTSEL by hand.
>
> **Responsiveness and a cleaner UI (later that night).** Measured, then fixed:
> repaints were whole strips or the whole screen, with flashing GC16, a
> second volume repaint, and a dirty-rect union bug that turned a key toggle
> into a full-screen repaint. Now: a list of small dirty rectangles, all
> loaded into the IT8951 and refreshed once over their bounding box
> (`it8951_update_areas`), non-flashing GL16 (mode 3) for UI changes, a GC16
> clean-up after 40 partials when idle. Measured per interaction: volume or a
> toggle ~0.6 s, menu move ~0.6 s, page open ~1.3 s (the body has to be
> streamed); GL16's ~0.5 s refresh is the floor. Input never replays: turns
> made during a paint arrive as one summed delta, input made while the screen
> changed is discarded (`local_epoch` / `inputs_discard`), and key taps the
> NeoKey latched during a paint are honoured only if under 300 ms old. The
> REST client services the UI while it waits (`rest_set_idle_hook`) and
> frames download into a second PSRAM buffer, so the knob no longer freezes
> during a server poll. All on core 0; core 1 is kept for audio. The UI was
> stripped back: no key numbers, no hints or footers, page name in the top
> bar, a single volume bar, status icons only when unusual.
>
> **UI, final (29 Oct, late).** Replaced "Bedside pages" with the click-wheel
> design Kayden chose (https://claude.ai/artifact/C9LQZGki2gwZMCTczx94ZZ),
> keeping the physical 4x1 keys: ⏮ · ▶︎❙❙ · ⏭ · MENU (orange), knob = wheel and
> centre button. iPod-style split list with a large preview, value scrubber,
> choice list. Measured: list scroll ~1.0 s (one GL16 refresh over rows and
> preview), value change ~1.0 s, screen change ~1.5 s (GC16), volume ~0.6 s.
> The server's dashboard 'Sound / Lights / AC / Alarm' columns were removed;
> the device's status bar shows that state. See `README.md` for the run-through and `docs/tesserae.md` for
> the protocol as used. The rest of this note is the original bench handover,
> with the sections below amended where the picture changed.

## Where things are

| What | Where |
| --- | --- |
| Bench driver (this handover's source) | `~/Documents/Projects/Jorgo/ed103tc2-pico-driver`, public at https://github.com/dmellok/ed103tc2-pico-driver |
| Spectra 6 sibling, same board and adapter | https://github.com/dmellok/el133-pico-driver |
| Existing Pico firmware with the Tesserae server pull (el133's parent, Pico SDK, C) | https://github.com/dmellok/tesserae-device-pico-bin |
| `tesserae-device-firmware` (checked 29 Oct: it is the **ESP-IDF** unified firmware for ESP32 boards, so it does not replace pico-bin as the Pico base; its `seeed_reterminal_e1003` board is the same IT8951 / ED103TC2 glass and its REST client shaped ours) | https://github.com/dmellok/tesserae-device-firmware |
| Readable reference for the device protocol (Python daemon: MQTT subscribe, PNG frames) | https://github.com/dmellok/tesserae-device-pi-png |
| Client proposal, with plan, BOM and the 29 Oct progress note | https://gist.github.com/dmellok/a3edbc30c2d0f969744f1ebe6a66f69b |
| Interactive screen/keys mock-up | https://claude.ai/artifact/34JYWiCdWGYzborfu1rGqV |
| WiFi credentials used on the bench | `ed103tc2-pico-driver/include/wifi_secrets.h` (gitignored) |

## Hardware facts verified on the bench

Board: Pimoroni Pico Plus 2 W (RP2350B, 16 MB flash, 8 MB APS6404 PSRAM on
QMI CS1 / GP47). Panel: Waveshare 10.3" e-Paper HAT, IT8951 controller, glass
ED103TC2, 1872x1404, 16 greys. Adapter: Hard Stuff "Pico to Pi Hat".

**Adapter pin map** (found by the firmware's own pin discovery; the vendor
pinout PDF is an unrelated ESP32-style table and is wrong):

| HAT signal | Pi BCM | Pico GP | Note |
| --- | --- | --- | --- |
| SCK | 11 | GP10 | SPI1 SCK |
| MOSI | 10 | GP11 | SPI1 TX |
| MISO | 9 | **GP12** | SPI1 RX, not GP9 |
| CS | 8 | GP8 | |
| RST | 17 | GP17 | active low |
| HRDY | 24 | **GP1** | HIGH = ready. GP23/24/25/29 are the RM2 wireless pins, so the adapter reroutes BCM23-25 (BCM25 reportedly GP28) |

Everything else the el133 verified (BCM22/26/27/16/15 to GP22/26/27/16/15) is
1:1. So the Pi SPI0 lines land on the Pico's SPI1 hardware pins; the bench
driver uses PIO SPI anyway, which works on any GPIO.

**Controller:** GET_DEV_INFO returns 1872x1404, image buffer `0x00119F00`,
FW `SWv_0.1.`, LUT `M841_TFA5210` (the 10.3" waveform; A2 = mode 6, GC16 =
mode 2, INIT = mode 0). HRDY stays low for **~820 ms after reset** while the
IT8951 boots; Waveshare's 200 ms is not enough on its own.

**SPI speed:** 12.5 MHz (PIO divider 3) is clean. 18.75 MHz (divider 2)
returned corrupted device info that still looked plausible (2040x1406), so
the init insists on three identical, printable device-info reads before it
accepts a speed. Fractional PIO dividers jitter SCK below the IT8951's minimum
pulse width; use integer dividers.

**Timings at 12.5 MHz with DMA double-buffering:**

| operation | stream | refresh |
| --- | --- | --- |
| full frame, GC16 | ~845 ms | ~630 ms |
| full frame, INIT clear | ~845 ms | ~1.9 s |
| 912x688 menu box, GC16 | ~205 ms | ~590 ms |
| 912x688 menu box, A2 | ~205 ms | ~190 ms |
| on-device JPEG 1872x1404 decode + dither | 7.8 s | |

**Still unconfirmed by eye** (the panel was driven headless from the serial
console): the horizontal mirror default (`EPD_MIRROR_H=1`, Waveshare's "mode
1" for the 10.3"), and grey rendition. **VCOM is -1.48 V** from the FPC label
and is now the build default (`-DEPD_VCOM_MV=1480` in `platformio.ini`); the
controller had reported 0.00 V on the bench, so the first flash of this
firmware is the first time the panel runs at its rated VCOM. Judge greys
only after that.

**Buttons:** the Pico Plus 2 W's BOOT button is on **GP45** (active low) as
well as the flash-CS BOOTSEL trick; the bench driver reads both. The HAT has
no buttons.

**Bench flash loop without touching the board:** the pico-sdk USB stdio
accepts the 1200-baud reset. `pio run`, open the CDC port at 1200 baud, wait
for `/Volumes/RP2350`, `cp -X firmware.uf2` there, then read the log with
pyserial (DTR asserted). Scripted as `tools/flash.sh` in this repo. Once the
board was lost from USB mid-reset and needed a physical replug, so keep that
in mind for unattended runs; it happened again on 29 Oct on the first flash
attempt of this firmware (the 1200-baud open returned "Device not configured"
and the board never re-enumerated).

## What to lift from `ed103tc2-pico-driver`

The bench driver is AGPL-3.0-or-later with third-party pieces listed in its
`NOTICES.md` (picojpeg public domain, Font24 and the PIO SPI / BOOTSEL code
BSD-3, Waveshare's IT8951 sequence MIT, MicroPython's PSRAM init MIT).

- `src/epd_io.c`, `include/epd_io.h`: PIO SPI (modes 0 and 3, integer
  divider), CS/RST/HRDY, DMA write with a second channel draining RX so the
  state machine never stalls. Reusable as is.
- `src/it8951.c`, `include/it8951.h`: init with pin probing and speed
  fallbacks, VCOM, run-time mirror, `it8951_show_pattern()` (full frame from a
  row generator), `it8951_update_area()` (any rectangle, x and w widened to
  16 px, mirrored in panel space), sleep, enhance-driving. Reusable as is; the
  diagnostics (`it8951_probe_matrix`, `it8951_probe_blind`) can stay for field
  debugging.
- `src/menu.c`: per-row compositing of a menu box and a one-line banner using
  Font24 at 2x. The pattern to keep is the **row generator**: the panel is
  always fed from `composite_row(y)` = content, then overlays, so overlays need
  no frame buffer and partial updates just slice rows. The proposal's key
  labels, status badge ("on battery") and local pages fit the same shape.
- `src/img_decode.c`: picojpeg to luma in PSRAM, Floyd-Steinberg to 16 levels.
  A Tesserae-served frame can skip this if the server sends packed 4bpp.
- `src/psram.c`: QMI bring-up, verbatim from MicroPython.
- `src/net.c` + `www/index.html`: WiFi join and a raw-lwIP HTTP server. Worth
  keeping as the on-device tuning page even in the product firmware. Note the
  PlatformIO picosdk builder always links the **threadsafe-background** cyw43
  arch: lwIP callbacks run from an interrupt-driven context, so they only
  queue commands and fill small buffers; slow work happens in the main loop
  under `cyw43_arch_lwip_begin/end`. `include/lwipopts.h` is the project's
  (the builder's btstack copy is later on the include path).
- `tools/`: `gen_sample.py`, `png2frame.py`, `make_sample_jpg.py`,
  `fetch_sample_jpg.py`. Frame format: packed 4bpp, high nibble = even
  column, 936 bytes/row, 0x0 black .. 0xF white, logical left-to-right.

Resources the bench firmware already uses on the RP2350: PIO0 one state
machine, two DMA channels, GP47 for PSRAM, GP23/24/25/29 for the radio, about
155 KB of SRAM with lwIP (82 KB of that is the SRAM preview buffer, movable to
PSRAM).

## What the proposal needs next

Mapped to the gist's plan. Phase 1 is done; Phase 2's panel bring-up is done;
Phase 2's Tesserae pull is implemented (unverified on the panel); Phase 3's
overlay mechanism is proven.

1. **Tesserae pull (Phase 2).** Done in code, 29 Oct: `src/net_rest.c` (the
   pico-bin REST client, ported, with a streaming sink for the 1.3 MB frame)
   and `src/tesserae.c` (zero-touch pairing, always-on poll, ETag/304,
   heartbeat, button events). Decision taken: **server-side dithering**. The
   server's `esp32_gray_bin` renderer (built for the Seeed E1003, same glass)
   emits exactly the packed 4bpp row format `it8951.c` streams, so the device
   does no decode; `img_decode.c`/picojpeg were dropped. The device registers
   as `kind: seeed_reterminal_e1003` (runtime setting; bare `esp32_client`
   got an 800x480 Spectra 6 panel from the Register card on the bench, so
   never that) with `gamut: gray_16`; the bedside's own catalog entry is in
   `tesserae/hardware/` for the server. Remaining: flash and verify end to end,
   then move the synchronous requests off the main loop (core 1 or event
   driven) before the knob arrives, because a poll blocks inputs for 1-3 s.
   lwIP gotcha found on the way: the picosdk builder compiles lwIP core against
   the bundled btstack `lwipopts.h` unless the project include dir is
   prepended (`scripts/lwip_prepend.py`), which shows up as
   `dns_gethostbyname` failing to link.
2. **Knob, keys, gesture (Phase 2).** Knob and keys done in code, 29 Oct:
   `src/seesaw.c` (Adafruit seesaw register map on I2C0 GP4/GP5),
   `src/inputs.c` (encoder delta + button, NeoKey keys with debounce and
   press/hold, NeoPixel backlights with a red night palette, hot-plug
   re-probe), key-label strip along the top edge in `src/menu.c`, and a
   bindings table in `src/main.c`: every input (key press/hold, knob cw/ccw/
   press/hold, BOOT short/long) runs an action chosen from the web page's
   Mapping table and saved to flash; "button:<name>" sends a server button
   wake. Unverified on the boards (no hardware session yet); the first thing
   to check is the seesaw HW_ID read (0x87 expected for both ATtiny817
   boards) and the encoder's direction sign. **The APDS-9960 gesture sensor was
   dropped (1 Nov 2026: not wanted).** The web page's virtual controller drives the same bindings, so
   the mapping can be set up and tested before the keys are soldered.
3. **Audio (Phases 2 and 4).** MAX98357A over I2S from PIO (pico-extras has
   `audio_i2s`); check the GPIO splitter's free pins against the pin map above.
   Stored loop first, then the generated rain and dawn chorus.
4. **Power (Phase 2).** PowerBoost 1000C mains-sense and battery-level lines
   through the splitter; "on battery" badge is one more overlay in
   `composite_row`.
5. **MQTT and HA (Phase 3).** Retained topics for key labels/actions, volume,
   alarm offset, menu items; HA discovery; alarm publish. lwIP's MQTT client
   (`lwip/apps/mqtt.h`) is in the SDK tree; the builder only compiles
   `api`, `core`, `port` and `netif/ethernet.c`, so the `apps/` source must be
   added to the build.
6. **Local pages (Phase 3).** Alarm, AC, lights, sound, settings as more
   row-generator overlays; A2 for navigation, GC16 when leaving a page.

## Suggested first steps in this repo

1. ~~Start from a copy of `ed103tc2-pico-driver`~~ Done.
2. ~~Set `-DEPD_VCOM_MV` from the label~~ Done (1480). **Flash, and confirm
   orientation on the test card by eye (black square top-left) before anything
   else.** Then `V` on the serial console should read back -1.48 V.
3. ~~Replace the demo screens with the Tesserae client~~ Done in code. Verify:
   `cp include/secrets.h.example include/secrets.h`, fill in WiFi and the
   server URL, flash, Register the device in Tesserae, bind a 1872x1404
   dashboard, confirm it paints and that `304`s are cheap at a 10 s poll.
4. Only then add I2C inputs, audio and MQTT, one at a time, each verified on
   the bench web page. The knob maps to `menu_move`/`menu_select`/`menu_close`
   and the keys to `tesserae_button("<name>")` in `src/main.c`.

## 2026-10-29: knob freeze fix and mobile web app

- **Knob freeze.** One failed I2C read used to mark the encoder lost and park it for 5 s, so the knob and everything driven by it went dead. Seesaw reads now retry three times. A board counts as lost only after 30 failures in a row, and it is re-probed every second. A soak test went from frequent dropouts to none.
- **Stall logging.** The main loop prints `stall: <phase> took N ms` whenever one phase runs past 400 ms, to catch any other freeze source over serial.
- **Command queue.** Web commands go into an 8-slot ring, so a burst from the app no longer overwrites a pending one.
- **Web API.** `/api/cmd?set=key|value` drives the local UI state: vol, rain_on, rain_lvl, rain_kind, sleep, lights_on, bright, colour, ac_mode, setpoint, fan, night, keylights, dash, alarm `i,h,m,on,daymask,early` (bit 0 = Monday), alarm_add, alarm_del. `/api/state` carries the same state under `ui`.
- **Mobile app.** Served at `/`. It polls state every 1.5 s, updates optimistically, and ignores polled values for a field for a few seconds after you touch it. The source is `www/app.src.html`.

## 2026-10-29: panel driver on core 1

- **What moved.** `src/painter.c` runs the IT8951 on core 1: streaming pixels and waiting out each refresh. Core 0 keeps the knob, keys, network and UI state and stays responsive during paints. In a stress test, state requests during paints answered in under 100 ms.
- **Jobs.** One at a time. Core 0's `paint_pump()` in `src/paint.c` submits the next job only when core 1 is idle, so changes made during a paint are painted once, as their latest state. Ten volume changes in half a second produced three paints.
- **Snapshot.** Core 1 paints from a frozen copy of the UI draw lists (`local_snapshot()`, about 80 KB SRAM) and of the content, frame pointer and banner. Core 0 can rebuild freely. Each core has its own scratch line, because the web preview renders on core 0 at the same time.
- **Page changes.** While a page-change paint runs, input stays unread and is dropped at the end, as before. During small updates, input acts immediately.
- **Frame buffers.** Tesserae waits before downloading into the buffer core 1 is still painting (`tesserae_set_buffer_guard`).
- **Flash writes.** `config_save()` parks core 1 with `multicore_lockout_start_blocking()`. `flash_safe_execute()` does not do this under PlatformIO, because the build never sets `PICO_FLASH_SAFE_EXECUTE_PICO_SUPPORT_MULTICORE_LOCKOUT`. Erasing flash with core 1 running hung the painter. Don't write flash any other way.
- **BOOTSEL read removed.** The QSPI chip-select trick cuts flash off for both cores. The BOOT button is read on GP45 instead, which is the same button on the Pico Plus 2 W.
- **Direct panel calls** from core 0 (VCOM, init, sleep, diagnostics) take `painter_lock()`.
- **Audio, later.** Put it on core 1 in DMA interrupt context at a higher priority than the painter loop. The painter is thread-mode background work, and the IT8951 tolerates pauses in SPI. Keep the inter-core FIFO free, because the flash lockout uses it.

## 2026-10-29: sleep sounds, streamed to the web app

- **Synth.** `src/rainsynth.c` is procedural. Rain is a filtered-noise wash with gusts, plus individual drops: noise ticks ringing damped resonators, with occasional near, low plops. Ocean is brown noise through a filter that opens with each wave, with foam on the break. Noise is brown-to-pink by intensity. All changes glide over about a second, so nothing clicks. Levels at full volume sit between −24 and −14 dBFS.
- **Where it runs.** A repeating timer on its own hardware alarm, created on core 1, renders 10 ms blocks into a 0.74 s ring. It tracks a real-time sample clock, so it can't drift, and after a stall it catches up by at most 200 ms. It renders only while someone listens and costs about 14% of core 1. The interrupt pre-empts the painter.
- **Streaming.** `GET /audio` sends endless raw PCM: signed 16-bit little-endian, mono, 22.05 kHz, about 44 KB/s, in batches of at least 46 ms. The web app plays it through Web Audio with about 0.35 s of buffering. To support it, the lwIP heap went to 32 KB and the server to 6 connections.
- **Sleep timer.** Now implemented in `local_sleep_tick()`. It arms when sound turns on or the timer changes, fades over the last minute, then turns the sound off on the panel too. `ui.rain.sleep_left_s` in the state shows the time left.
- **When a speaker lands.** Feed an I2S DAC from the same ring by DMA. Move `on_timer` and `rs_render` to RAM with `__not_in_flash_func`. Defer `config_save()` while playing: the flash lockout pauses core 1 for the erase, and the ring only covers about 0.7 s.
- **Build.** `scripts/build_www.py` stamps the page's hash into `src/www.S`. SCons rebuilds by content, so before this, edits to the page did not reach the firmware.

## 2026-10-29: rain controls, thunder, config moved

- **Rain controls.** `rs_params_t` gains patter, wash, tone, wind, surface (open ground, leaves, tin roof, window), thunder (how often), thunder_near (far rumble to overhead crack) and strike (roll now). The web app shows them under "Shape the rain". The panel's Rain menu gets "Falling on" and "Thunder" (Off, Distant, Storm). Thunder is several overlapping low swells through a filter that opens on each peak. Near strikes add a crack and crackle and briefly lift the rain. Distant thunder sits about 6 dB over the rain, and a close strike peaks about 14 dB over it. `tools/render_rain.c` renders every scene.
- **Settings survive reboots.** Volume, sound, intensity and every shaping control persist in flash blob slot 1 (`config_blob_*`, magic "SND2"), saved 4 s after the last change.
- **Config moved from 2 MB to 15 MB.** The firmware image is about 2.6 MB, so the old sector sat inside the embedded test card. Every save corrupted a strip of the card, and every flash wiped the config. `config_load()` migrates a valid old copy once.
- **SomaFM was built, then removed as out of scope.** The device had chosen stations and polled now-playing, and the phone played the stream. If a radio comes back, SomaFM's stream servers refused the device's self-identified client with 403. The phone's own browser played fine.

## 2026-10-30: dawn chorus and the device alarm clock

- **Recordings.** Six species: Australian magpie, grey butcherbird, superb fairy-wren, eastern whipbird, red wattlebird and laughing kookaburra. The clips come from Wikimedia Commons, all CC BY-SA 4.0 or public domain, with credits in NOTICES.md. I picked each clip from spectrograms, and the cuts are in `assets/birds/clips.json`. The fairy-wren reels come from a mixed woodland soundscape, band-passed above 4 kHz. The bell miner was dropped: the only suitably licensed recordings are distant and hissy. xeno-canto's API now needs a key, and Freesound had nothing isolated for these species. Regenerating the clips needs the decoded source WAVs: `tools/make_bird_clips.py <dir>`.
- **Engine.** `src/birds.c` runs six voices that play clips straight from flash (mu-law), with ±4% pitch and a random distance that sets gain, a low-pass and the reverb send, plus a small Schroeder reverb. The conductor brings species in by intensity: magpie at 0, butcherbird 0.12, fairy-wren 0.25, whipbird 0.4, wattlebird 0.55, kookaburra 0.75. Gaps shrink as intensity rises. Birds mix after the master volume, under their own "alarm volume" (`bird_vol`), and the sleep sound fades out as the chorus builds. Core 1 runs at about 15% with the chorus playing.
- **Alarm clock on the device.** `local_alarm_tick()` uses the server's clock: the Date header plus `tz_offset_seconds`, falling back to the offset in `local_time`. In each alarm's wake window ("wake up early", else 10 min) the chorus climbs from 0.05 to 0.8 and the phase is PREWAKE, with lights on. At the alarm time it rings at full. Knob press stops, a key or turn snoozes 9 min, it gives up after 30 min, and a "Once" alarm switches itself off. Tested on the device: alarm set 2 min ahead, build-up, ring, snooze and stop all worked.
- **Controls.** Panel: Menu → Alarms → Dawn chorus, with a switch per bird (switching one on plays it), alarm volume and preview. Web app, Alarms tab: the same, with a play button per bird, a 90 s preview, and Stop and Snooze while ringing. API keys: `birds` (mask), `bird_vol`, `audition` (bird index), `chorus_preview` (seconds, 0 stops), `alarm_stop`, `alarm_snooze`. Settings persist in blob slot 1, now magic "SND3".
- **Until there is a speaker,** the chorus is only heard through Listen on a phone, because the audio engine renders only while someone listens. With a DAC, render always.
- **Flash** is now 4.4 MB with the clips, and a flash takes about 2 minutes.

## 2026-10-30: synthesised birds, Home Assistant over MQTT

- **Synthesised birds.** Four species were added in `src/birds.c` for variety: bell miner (pings), spotted pardalote ("sleep-may-be"), golden whistler (rising whistles and a whip crack, or "ee-CHONG") and crimson rosella ("too-ee-too", or "cussik"). Each call is built fresh from notes: a sine with a little 2nd and 3rd harmonic, a pitch contour, attack, release and optional vibrato. They join the same conductor, distance and reverb as the clips, at matched levels. Saved settings from before switch them on once (the `pad` flag in the SND3 blob).
- **Home Assistant (`src/ha.c`).**
  - **Connection.** lwIP's MQTT client, compiled from the SDK by `src/vendor/lwip_mqtt.c`, with buffers raised in `lwipopts.h`. Broker settings are in the web app's Device tab, saved in blob slot 2 with magic "HAC1", and can be seeded from secrets.h `MQTT_*`. The password is hidden in logs.
  - **Discovery.** On connect it sends 78 retained configs under `homeassistant/<component>/bedside_<mac6>/<key>/config`, one HA device. It re-announces when HA's birth message (`homeassistant/status online`) arrives.
  - **Topics.** State is the `/api/state` "ui" JSON on `bedside/state`, published on change at most every 250 ms. Diagnostics go to `bedside/diag` every 60 s. Availability is `bedside/status`, with a last will of "offline". Events (prewake, alarm_ringing, alarm_snoozed, alarm_stopped, thunder, chorus_preview ...) go to `bedside/event` for HA's event entity.
  - **Commands.** HA writes to `bedside/set/<key>`. `ha_translate()` maps each one onto the web API's command path, so both behave the same. Selects send option indexes through command templates. Alarm slots use text entities: time as `HH:MM`, and days as "Mon Wed Fri", "Weekdays", "Weekends", "Every day" or "Once". A slot's entities are unavailable while that alarm doesn't exist.
  - **Tested** against a local Mosquitto: all 78 configs are valid JSON, and every value, command and availability template renders under Jinja2 against the real state. Commands for volume, selects, the half-degree setpoint, bird switches, alarm time, days, window, add and delete, and thunder all worked, and the event arrived. The birth message re-announces. Not yet tested against a real Home Assistant instance.
  - **Lights and A/C** are the panel's own intent state. Map them to real HA entities with automations.

## 2026-10-30: live dashboard (D1), new status bar, more settings

- **Live dashboard.** Dashboard 0, "Live", is drawn by the panel (`build_live()` in `src/ui_live.c`) over a white page (`CONTENT_LIVE` in `src/screens.c`). Dashboards 1 and 2 are the server's rotation. The keys cycle Live, Bedside, Tomorrow. Server frames that arrive while Live is up are kept for later.
  - **Layout,** from mock-up D1: the clock in a new 214 px light face, the next alarm with a countdown ("on Monday" when more than a day away), and the dawn chorus start. Below that, the tonight timeline: now, when the sleep timer stops the sound, sleep, the chorus, sunrise (computed on the device, NOAA equations, location in the web app), then the alarm. Then seven soft tiles: outside with an hourly rain chart, bedroom with a 12-hour trend, washing, security, bins, next event and A/C. A tile turns black only when it needs you.
  - **Drawing.** New ops: `OP_RRECT` (rounded fill), `OP_LINE` (thick segment) and `OP_DASH` (dashed rule). New fonts: `clock214` and `ui72`.
  - **Refresh.** The header repaints each minute (GL16). The header and timeline repaint when the alarms, sleep timer or sound change. A tile repaints when its value changes.
  - **Values** come from `src/live.c`. Each tile's source is an HA entity id (via MQTT Statestream), a topic, or `bedside/live/<tile>`. `ha.c` subscribes to them all. See `docs/live-dashboard.md` for the HA configuration.
  - **Tested** against a local Mosquitto broker: all 14 values arrived, a tile turned black on "done" and on an unlocked door, and the page repainted. The bedroom trend needs 30-minute samples and hasn't been watched over hours yet.
  - **printf has no floats in this build,** so `live_fmt_dec()` formats decimals. Don't use `%f`.
- **Status bar** (every screen). Left: volume and the sound. Right, right-aligned: the sleep timer's stop time, alarm, A/C and lights when set, then the HA and Wi-Fi icons. Night, battery and offline appear only when true.
- **Settings page.**
  - **Rows:** night mode, auto night (from 21/22/23:00 until 07:00, switching only at the edges so a manual change holds), key lights, key colour, menu key colour, night colour (9-colour palette, `inputs_set_colours()`), knob light, clock (24 or 12 hour), snooze (5/9/10/15 min), refresh screen, status, restart, and reset everything (confirm screen).
  - **Saving:** blob slot 4, magic "SET1". The web app's Device tab has the same settings, and they're in HA discovery too (85 entities now).
  - **Master reset** (`config_erase_all()`) erases the config and blobs 1 to 8, then reboots. The device re-seeds Wi-Fi and server from secrets.h and re-registers. It is not tested on the bench panel, because it would wipe the user's alarms and pairing.

## 2026-10-30: full refresh once input settles

- Partial (GL16) updates fade blacks a little each time. Any partial update the user causes, within 3 s of a knob, key, web or HA input, marks the screen as touched. Once input has been quiet for 4 s (`SETTLE_MS` in main.c), the panel does one full GC16 refresh.
- Background updates don't count: the live page's minute clock and HA values keep the slower clean-up (40 partials and 20 s idle), so nothing flashes every minute at night.
- Verified on the device: a volume change gave one partial paint and then one full refresh about 4 s later, and nothing after that.
- Still worth trying for faded pages: the IT8951's "enhance driving" register (`/api/cmd?enhance`), which the firmware never sets at start-up.

## 2026-10-30: Mk II UI (flashed to the bench panel)

Design and rules: https://claude.ai/artifact/Gxywayio7myr4sh2UwxMxH. Compiles clean
(`pio run`, RAM 87.1%). Flashed 30 Oct: strip, confirmation box and grouped Settings checked from the web preview; physical key holds and the card layouts not yet tried by hand.

- **Home screen.** On a server dashboard (not Live) the top bar and status bar are
  gone: the dashboard plus one overlay (`build_overlay()` in `src/ui_overlay.c`). Strip
  176 px along the bottom (default), cards down the left (432 px), cards along
  the bottom (324 px), or off. Items are one line each (icon + value): clock,
  alarm, sound, room, connection; default clock, alarm, sound. "At night: Clock
  only" keeps the same size. A lost connection always shows. Live keeps its own
  layout.
- **Viewport.** `tesserae_set_viewport()` from `overlay_apply()`; sent on the
  heartbeat as `viewport`; frames of the viewport's size are accepted and placed
  by `dash_row()` in `src/screens.c` (docs/tesserae.md). The server side is not done.
- **Confirmations.** `toast()`: a box over everything for 1.5 s after a key
  action or a volume change on the home screen, drawn in the ring layer (now
  composited last), expired in `local_live_tick()`.
- **Keys.** Keys 1-3 run their press / hold bindings (`key_run()` in main.c);
  `local_key()` only handles MENU and the ringing alarm. Defaults: press rain /
  lights / AC, hold `dash.prev` (new action) / `dash.next` / `night`. Untouched
  old hold defaults (open.sound/lights/ac) migrate on load (`migrate_holds()`).
  Knob hold: Back by default (`local_back_up()`, nothing on the home screen);
  any other binding replaces it. The top bar's key icons follow the bindings.
- **Settings, grouped.** Home screen, Night, Keys and knob (Key 1-3 → Press /
  Hold, Knob hold, MENU key, brightness, colours, knob light), Time and clock,
  Device.
- **Night.** No more red: the keys keep their day colour at 12% ("Keys at night:
  Dim") or go dark ("Off"). `night_col` is kept in the blob and HA but unused.
- **Time.** "Set automatically" (default: Date headers + Tesserae's offset), a
  zone override with AU/NZ daylight-saving rules (`tz_offset_at()`), and Time /
  Date set by hand from the board's timer when automatic is off. The hand-set
  time is not kept across a reboot (no RTC).
- **Settings blob** slot 4 is now "SET2" (16 bytes); SET1 migrates.
- **Web app** (Device tab): a keymap with Key 1-3 press / hold and Knob hold,
  a Home screen card (overlay, what it shows, the viewport sent), Keys at night,
  time zone and automatic time. `set=` keys: `night_keys`, `overlay`, `show`
  (bit mask), `at_night`, `tz`, `auto_time`.
- **Not done:** HA entities for the new settings; the server rendering at the
  viewport.

## 2026-10-30: Screen updates setting (flashed)

Settings → Device → **Screen updates** (web app: Device → Panel; `set=refresh_mode|0..2`;
saved in the SET2 blob's `refresh_mode` byte): **Fast** (partial GL16/A2, then GC16 once
input settles: the old behaviour), **Clean** (every change painted with GC16, just its
areas), **Full** (every change repaints the whole panel with GC16). Applied in
`paint_pump()` in `src/paint.c`. Clean is the default (Kayden found it best; Full "didn't seem to work" on the glass, cause not yet known). Under Full, each change is ~1.5 s with
a flash (two paints for a key action: the change, then the confirmation clearing).

## 2026-10-30: faded full refreshes (driver fix, flashed)

Full-screen GC16 came out very faded (patches were fine; power and enhance-driving ruled out).
Compared with Waveshare's EPD_IT8951.c and the E1003 driver in tesserae-device-firmware
(`fw/src/panel/drivers/it8951_gray.c`); two differences, both now in `src/it8951.c`:
- **Forced waveform temperature, 14 C** (`apply_temp()`, CMD 0x0040, re-applied on every
  init). This board gives no temperature reading. Full GC16 went from 627 ms to 1015 ms: a
  longer, stronger waveform. `/api/cmd?temp=N` to try others (0 = controller default).
- **INIT before a full-screen GC16 once anything has been shown** (`s_ref_stale` in
  `paint()`): GC16 derives each pixel's drive from the controller's reference image, and a
  full GC16 after earlier refreshes under-drives (dmellok/tesserae#274). A full refresh now
  costs ~2.2 s more. `/api/cmd?cleanfull=0` turns it off for comparison.
- **STANDBY between updates: does not work on this board.** Sent after each refresh (as the
  E1003 driver does), the controller's HRDY stays low and the next command times out, so
  painting stops. Left in the code, off by default (`s_standby`; `/api/cmd?standby=1` to try).
- VCOM −1.55 V was tried live; no visible improvement reported; back at −1.48 V.
- Found the bench panel back on Screen updates = Fast after the reflashes (the Clean choice
  had not stuck); set to Clean again, saved, and it survives a reboot now.
- **ROOT CAUSE FOUND: the SPI clock.** At 12.5 MHz a full-screen solid black (`/api/cmd?pattern=black`)
  came out dark grey with lines: pixel data was being corrupted on the way in, which reads as
  lighter greys everywhere (the "faded" screens). At 4 MHz (`/api/cmd?spihz=4000000`, what the
  E1003 driver uses) solid black is solid. Default is now `-DEPD_SPI_HZ=4000000` in
  platformio.ini (full-screen load ~2.5 s instead of ~0.85 s). The VCOM / temperature sweeps
  above ran on corrupted data, so don't trust them; VCOM is back at the rated -1.48 V.
  Diagnostics kept: `pattern=black|ramp`, `temp=`, `cleanfull=`, `standby=` (broken).
- **SPI settled at 6.25 MHz** (platformio.ini). Test any clock with BOTH `pattern=black` and
  `pattern=ramp`: 7.5 and 9.4 MHz passed black but striped the greys.
- **Second pass.** A screen change or full GC16 still looked faded until something redrew it
  (a knob turn), so `paint_pump()` now follows those with a GL16 pass over the same areas
  with no reload (`PJ_REDISPLAY` / `it8951_redisplay_areas()`), ~0.55 s, no flash.
- Waveform temperature default is 24 C (judged best); VCOM back at the rated -1.48 V.
- Live (dashboard 0) still has the old top and status bars, by the Mk II rules; the panel boots on it.
- **Final: SPI 12.5 MHz with 12 mA / fast-slew pins** (`EPD_DRIVE_MA`, `EPD_FAST_SLEW` in
  platformio.ini; `/api/cmd?spidrive=12f` live). The corruption was soft edges from the
  default 4 mA / slow-slew pins, not the clock as such. Clean for black and the ramp.
- **Waveshare setup restored** for the rest: waveform temperature not forced, INIT only at
  start-up (`cleanfull` off), standby off; the GL16 second pass after screen changes stays.
- **Rain web stream**: the sample ring is ~4 s in PSRAM (+6 MB) instead of 0.74 s in SRAM, and
  the web player keeps a 1 s cushion; frame downloads no longer gap it.
- **Vertical lines on dithered dashboards** (31 Oct). Not the SPI clock (same at 12.5, 9.4 and
  7.5 MHz; the panel's own copy of the frame is clean). Two causes found: the GL16 second pass
  streaked dithered greys (now off; `/api/cmd?echo=gl16|gc16|off`, and it only ever applies to
  non-full screen changes), and drawing over the old screen without INIT left traces (INIT
  before full GC16 is back on by default, `cleanfull`). Faint lines may remain: reseat the
  panel's FPC at the HAT next.
- **Power supply was the last piece** (31 Oct): the remaining faint vertical lines went away on a
  good PSU. Some workarounds above (INIT before every full GC16) may no longer be needed; re-test
  with `/api/cmd?cleanfull=0` before keeping their cost in speed.

## 2026-11-01: OTA from GitHub, boot screen, WiFi setup, dashboard picker

- **OTA** (`src/ota.c`): A/B partitions + try-before-you-buy (Raspberry Pi's
  `pico_w/wifi/ota_update` sequence). Lessons, all fixed: the boot ROM needs a
  4 KB workarea for `rom_explicit_buy` (3264 gave -13); **the buy writes flash,
  so it must run before core 1 starts** (core 1 paints from flash; a buy under
  it killed core 1 and the next settings save hung waiting for it); settings are
  read through `XIP_NOCACHE_NOALLOC_NOTRANSLATE_BASE` (XIP_BASE is remapped onto
  the running slot); a trial (TBYB) image only starts from a flash-update reboot,
  so USB installs (`.uf2`) are normal builds and only the OTA `.bin` is TBYB.
  `picotool` v2.0.0 here; copying a UF2 onto the BOOTSEL drive fails silently
  once partitioned.
- **HTTPS**: mbedTLS 3.6.2 built by `scripts/build_mbedtls.py`
  (`include/bedside_mbedtls_config.h`: the name matters, a plain
  `mbedtls_config.h` loses to mbedTLS's own), lwIP altcp with the SDK's patched
  `altcp_tls_mbedtls.c`, a 1 MB PSRAM heap for mbedTLS and cJSON
  (`src/psram_heap.c`). Handshake ~1.5 s. Certificate dates are not checked.
- **PSRAM map**: frame 0, download 2 MB, preview 4 MB, heap 4.5-5.5 MB, audio
  6 MB, OTA chunk 6.5-7.5 MB, frames.json 7.5 MB, log 7.75 MB (64 KB).
- **Boot screen** (CONTENT_BOOT in `src/screens.c`): the official lockup
  (`assets/brand/`, `tools/gen_logo.py`) and the boot log; WiFi joins async.
- **WiFi setup** (net.c, vendored DHCP/DNS servers): see README.
- **Dashboard picker** (Tesserae 0.498 `frames.json`, `/frame?page=`).
- Diagnostics kept: `https=<url>`, `showsetup`, `wifisetup`, the `loop` phase in
  the state JSON.

## 2026-11-01: file storage, desktop web app

- Slots shrank to 5.5 MB (`tools/pt.json`; firmware is 3.6 MB since the
  1.3 MB test-card image went, the Test card is now a generated pattern). A
  panel on the old table keeps working with 1 MB of storage; `tools/partition.sh`
  moves it to the new one (settings survive).
- `src/store.c`: region from the partition table's end to the settings at
  15 MB. Ask the ROM one partition at a time (`PT_INFO_SINGLE_PARTITION`); the
  all-partitions layout read wrong and put the store inside slot A. Upload
  chunks land in PSRAM at 5.5 MB and are written from `net_poll()` (main
  context), never from the lwIP callback. One 4 KB SRAM staging sector is shared
  with the updater (`config_sector_buf()`); SRAM is at ~98%.
- USB flashing paints "Updating firmware" first: `tud_cdc_line_coding_cb` is
  ours (`PICO_STDIO_USB_ENABLE_RESET_VIA_BAUD_RATE=0`), with a 6 s alarm that
  resets anyway.
- OTA lessons: TCP_WND must exceed one 16 KB TLS record (altcp_tls opens the
  window only as records decrypt); GitHub's signed asset redirect is ~1 KB.
- Headless Chrome needs `--disable-features=AudioServiceOutOfProcess,AudioServiceSandbox`
  for `decodeAudioData` to return (for testing the converter).

## 2026-11-01: speaker, battery, wind, recordings

- `audio.c`: I2S is pico-extras' audio_i2s program built with the
  `pio_encode_*` helpers (no pioasm in this build), two DMA channels
  ping-ponging over 2 x 256 frames in SRAM, refilled in a DMA_IRQ_1 shared
  handler on core 1 from the ring, ~50 ms behind the writer (with a warm-up so
  it never plays stale ring data). Rendering now runs while the speaker plays
  as well as for web listeners. Verified on the bench without the amp: the
  buffers refill (`hw.i2s_fills` in the state JSON); not yet heard.
- `power.c` is untested against hardware (not wired yet). A gesture sensor
  (APDS-9960) driver was written then removed the same day: not wanted. The
  hardware settings blob keeps its bytes as reserved so saved settings load.
- `rainsynth.c`: RS_WIND and RS_RECORDING. The recording is decoded in place
  from flash (store.h format); verified by correlating the web stream with the
  uploaded file (0.994). `tools/render_rain.c` levels: wind L1/L3/L5 at about
  -26/-20/-17 dBFS RMS, rain L3 -19.
- printf here has no float support: format numbers as integers (mV).
- Menu lists move exactly one row per detent (acceleration only on values).

## 2026-11-01: SRAM and host tests

- SRAM 98.4 % -> 78 %: the 82 KB SRAM preview fallback is gone (no PSRAM =
  no preview) and the SRAM audio ring is 4096 samples (PSRAM replaces it at
  boot). Next-biggest if more is needed: the local UI draw lists (L_*/P_*,
  8 x 20 KB), read per row by the painter on core 1.
- `src/alarm_sched.c`: the alarm decisions pulled out of local.c, unchanged in
  behaviour; verified on the panel with a one-off alarm (prewake, chorus
  0.08 -> 0.74 over a 1 min window, rang on the minute).
- `tests/`: 31 tests, 202 checks. Each was checked by breaking the code it
  guards (mutation check), including the store free-space bug of 1 Nov.
  `store.c` builds for the host with `-DSTORE_HOST` against `tests/host/`.

## 2026-11-01: the fade, found

The IT8951 picks its waveform by temperature, and its sensor (an SE95 on the
HAT, per Waveshare's schematic) measures the board, not the glass. The board
warms with every refresh, so after a warm day it chose a hotter, shorter table
and under-drove 20 C glass: a uniform fade, worse the longer it ran, and
"reboots into a good or bad state" because the single force at init could be
missed. Now: temperature read properly (cmd 0x0040 arg 0 answers TWO words,
sensor then forced; we had read one), the force re-sent before every display
(as Seeed/FrameOS do for this glass), VCOM checked before each paint with a
re-init and full repaint if the controller lost its settings, and the forced
value a saved setting (Settings > Device > Waveform temp; web app Panel card;
`wf_temp` 0 = default 20). Bench: sensor 23 C with the room at 20.
Keep the forced value within ~5 C of the real glass temperature: too low is
over-drive (ghosting over time), not damage; wrong VCOM is what damages panels.
Also: Screen updates must be Clean, not Fast (Fast's GL16 partials accumulate
for ~40 min before cleanup). Research sources in the session transcript.

## 2026-11-01: navigation speed, and what the references say about the fade

Reference material read: IT8951 datasheet (V0.2.4.3), Waveshare IT8951 HAT
schematic and example code, E Ink's AF waveform mode declaration, the TPS65185
datasheet, and the E1003 / ESPHome / FrameOS / Seeed / FastEPD drivers for
this glass (extracts in the session scratchpad). Findings that changed code:
- **DPY_AREA is queued, not parallel.** N areas in one job cost N waveform
  runs (4 areas: 2.8 s). `it8951_update_areas` now loads each area and
  refreshes their bounding box once; a partial update only drives pixels
  whose value changed, so the picture is identical.
- **Rendering was full-width per row**: a 59 px gutter cost a full render of
  every row it spans (570 ms). `layer_row` now clips to the columns being
  streamed (`it8951_stream_window`).
- **Menu open merged the content and the strip** (5 px apart, merge gap 32)
  into a full-screen job, which took the INIT clear and a flash every time.
  `mark_screen` no longer marks the strip.
- Quick menu steps: DU on the changed rows plus the turn-count gutter as
  separate load areas (one refresh), 183 + 441 ms; a GC16 settle pass over
  list + preview 450 ms after the knob rests (dropped if a turn beats it).
  DU on this panel at 20 C forced is 441 ms (E Ink's typical: 260 at 25 C).
- SPI: 18.75 MHz (the next integer divider) fails the GET_DEV_INFO handshake;
  12.5 MHz is the ceiling. `spitest` (memory burst read-back, cmd 0x0012/13/15)
  reads real image memory but not the rows just loaded; the address unit or
  the FIFO protocol is still wrong, so it is a diagnostic in progress.
- Not applied, with reasons: Enhanced driving (reg 0x0038 = 0x0602) is for
  blur from a long FPC per Waveshare, not contrast; A2 would halve the step
  time but needs black/white source pixels and the rows carry anti-aliased
  greys; STANDBY between refreshes (what Waveshare's demo and the E1003 do)
  hangs HRDY on this board, and the driver comment's claim that SYS_RUN
  washes the image out over minutes was not reproduced. If a fade ever
  appears minutes after a paint with the temperature forced, try
  POWER_SEQ (cmd 0x0038 arg 0) after each refresh.
- Job trace: every submitted paint logs `paint: job <full|areas> mode M, N
  rect(s)`; `s_trace_marks` in `src/ui_core.c` logs every dirty rect.

## 2026-11-01, evening: USB loads were landing in the wrong slot

With the A/B table, `picotool load` picks a partition itself; the firmware
wipes the other slot at boot, so a load into the non-booting slot was erased
and the previous build kept running. Several of today's builds never ran
because of this. `tools/flash.sh` now asks the panel which slot boots
(`ota.slot` in /api/state) and loads with `-p <slot>`; it also refuses to
request BOOTSEL unless the panel is on this Mac's USB (otherwise it sits in
the bootloader until power-cycled). Every build is stamped (`build` in
/api/state and the boot line): check it after every flash.
Also: DU/A2 loads now carry black-and-white pixels so the controller's
"image on the glass" record is right; loading greys for a DU refresh left
later paints under-driving (faded) wherever the menus had been.

## 2026-11-01, late: the fade was the ribbon cable

`src/test_paint.c` (`pio run -e paintest`, load with `picotool load -x -p
<booting slot>`) drives the controller with Waveshare's reference sequence and
nothing else; commands over USB serial paint wedges/black/white/checker and
change one thing at a time (bpp, packed write, temperature, VCOM, mode,
enhanced driving, SPI clock). With it, the 16-step wedge was still faded and
streaky: not our paint path. Reseating the panel's FPC (ribbon) cable fixed
it: same wedge, same settings, black black and 16 clean steps. A marginal
FPC explains the whole history (came and went with handling, warmth and
time; every software change only ever helped "a bit"). After reseating with
power on, the controller needed a reset (`i`) before paints showed.
If it fades again: reseat the FPC first, then `tools/flash.sh` is not the
tool, the paint test is (load it, `r`, look).
Known: a 1 MHz full-frame load in the paint test hangs/crashes the board
(unresolved; 12.5 MHz is fine). The temperature forcing, VCOM check and DU
record fix stay: they are correct and cheap.

## 2026-11-02: the fade, measured and tuned

- `spitest` works now (the controller keeps one byte per pixel, so the burst
  read returns 4-bit loads expanded): 18,720 pixels, five passes, all exact
  at 12.5 MHz. The data path is clean; the fade is on the glass side.
- Caught in the act: a partial GC16 refresh of an area lightens it a little
  every time, even with identical pixels and even in the bare Waveshare
  sequence (`test_paint` `r` then `a` x4). The clock's minute tick did this to
  the strip every minute; menus and tiles likewise. A full INIT + GC16 resets
  it, which is why every "fix" looked good right after its repaint.
- VCOM sweep with that test (same pixels, four partials): -1.30 worse,
  -1.48 (the label) drifting, -1.66 better, -1.85, -2.00, -2.15 and -2.20
  better still with clean whites, -2.45 greys the whites. -2.20 darkened the greys
  over a morning's use, so -2.00 V is built in (-DEPD_VCOM_MV=2000). Drift
  lighter = go more negative; greys/whites darkening = go back.
- Firmware: strip changes are marked by diffing the strip layer before and
  after rebuild() (`mark_changed`), so the minute tick refreshes the digits
  only; every partial counts towards a full clean refresh (30 partials or 45
  minutes, idle 20 s, home screen); panel rails off after 4 s idle.
- Custom waveforms: possible in principle (the table lives in the HAT's
  flash, replaceable with the IT8951 USB tool) but E Ink's files are
  proprietary and per-lot; a wrong waveform can damage the panel. Not pursued.

## 2026-11-02, midday: making it predictable

"Sometimes fine, sometimes bad" is where in the partial-refresh cycle you
look: best right after a full INIT + GC16, a little worse with each partial.
Now deterministic: a full clean refresh 15 s after the last interaction if
any partial happened (all modes; SETTLE_MS), and every N minutes while idle
(Settings > Device > Clean refresh every; web Panel card; default 10,
`clean_min`), plus after 30 partials. The panel rails stay on again: the
first refresh after powering them up looked weak, which made the fade look
bimodal (`epdpower=1` re-enables idle power-off to test). Screen-updates mode
is now cosmetic: GL16 is never used, and the settle refresh runs in every mode.

## 2026-11-02, afternoon: modular firmware

`src/local.c` (2,800 lines) and `src/main.c` (1,500) are now eleven modules, one
per concern, with the public API unchanged (`include/local.h`). Behaviour is
identical: the split was mechanical (cut along the section comments, `static`
dropped only from what crosses a file, declared in one internal header each),
then compiled and flashed. Flash grew 1 KB (lost cross-module inlining).

- **The UI** (`src/ui_*.c`, sharing `include/ui_internal.h`): `ui_core.c` state,
  option tables, dirty regions, `rebuild()`, the repaint regions, init and the
  ticks; `ui_draw.c` the draw list and row rendering; `ui_menu.c` the
  click-wheel menus (tree, row model, top bar, navigation, every input);
  `ui_live.c` the Live dashboard, status bar, date and clock; `ui_overlay.c`
  the home-screen overlay, toasts, the update card; `ui_alarm.c` the alarm
  clock, dawn chorus and sleep timer; `ui_api.c` the web app's direct control,
  ha.c views, settings persistence, power and the state JSON.
- **The application** (sharing `include/app_internal.h`): `main.c` boot, the
  main loop, inputs and bindings, config seeding, the sound glue; `screens.c`
  content kinds, boot and setup screens, the banner, `composite_row()`;
  `paint.c` the painter's snapshot and pump, the clean-refresh policy, clears
  and full repaints; `commands.c` the serial and web command set, state JSON
  and preview, the console log, field diagnostics.
- Each header lists its shared variables and functions under the module that
  defines them. Something used by one module only stays `static` in it. When
  a function moves between modules, move its declaration to the new group.
- The build stamp (`APP_BUILD`, main.c) is the one thing `tools/flash.sh`
  touches to refresh; the state JSON reads it from there.

## 2026-11-02, late afternoon: release 0.3.0, and why the GitHub check sometimes failed

- **v0.3.0 released** (tag pushed, `release.yml` built it, notes written by hand:
  `gh release edit v0.3.0 --notes-file`). `--generate-notes` gives only a
  compare link on this repo (no PRs), so write the notes.
- **"ota: release list unreadable (… error at -1)"**, intermittent since the
  first OTA work, was GitHub answering `Transfer-Encoding: chunked` now and
  then: the body began `707E\r\n[{…` and cJSON parsed "707" as a number
  (`error at -1` = the parse *succeeded* but was not an array). The REST client
  never de-chunked. Fixed with `src/http_chunked.c` (a byte-at-a-time decoder,
  host-tested in `tests/test_misc.c`), used by `net_rest.c` for sink bodies as
  they stream and for small bodies in place. The failure path now dumps the
  first 60 bytes of the buffer, so the next "unreadable" explains itself.
- **The build stamp was stale** (`build` in `/api/state` showed the previous
  build after a flash). PlatformIO decides what to recompile by file content,
  not mtime, so `touch src/main.c` did nothing; `tools/flash.sh` now also
  removes `main.o`. ALWAYS check `build` after a flash.

## 2026-11-02, evening: the speaker is in; the click, the tuning page, the desktop app

Kayden wired the amp and speaker (works), and reported a sharp click now and
then while changing sound settings, and that the bird calls can be very sharp.

- **The click was the settings save.** Every sound/hardware/panel setting is
  written to flash 3-4 s after the knob stops; the write parks core 1 (the
  multicore lockout) for the 50-60 ms sector erase + program, and the I2S DMA
  had only two 11.6 ms buffers, so the amp ran dry: a hard cut, then a hard
  restart. Now `I2S_FRAMES` is 2048 (two 93 ms buffers in SRAM, DMA keeps
  playing through the write), the reader sits a buffer plus 20 ms behind the
  writer, and playback fades in over 12 ms whenever it (re)starts and fades
  out before any gap it can't cover. `ui.spk.dropouts` in `/api/state` counts
  gaps; verified: saves during playback leave it unchanged. SRAM +14 KB (89.9%).
- **Speaker tuning** (`src/spk_dsp.c`, host-tested): per sample on core 1 in
  the DMA fill, low cut (60-160 Hz), bass shelf at 200 Hz (±8 dB), treble shelf
  at 3 kHz (-12..+6 dB), a "soften" low-pass (8..3 kHz) for sharp highs, level
  trim (-12..+6 dB) with a glide, and a peak limiter (gentle -6 dB / firm
  -12 dB). Settings in the hardware blob's spare bytes (defaults read as zero;
  older blobs load unchanged). Panel: Settings > Device > Speaker tuning;
  web: the Speaker card / page; keys `spk_gain|bass|treble|soft|hpf|limit`.
  A test sound (`test` 1-4: pink, 1 kHz, 100 Hz, sweep) plays for 20 s at the
  current volume whether or not the sleep sound is on.
- **Bird softness** (`bird_soft`, default 35, Dawn chorus > Softness): two
  one-pole low-passes on the bird bus alone, 9 kHz (natural) down to 1.6 kHz;
  the rain is untouched. The test checks the whistler's top end drops to under
  35% while most of the call remains.
- **The desktop app** (`www/desktop.src.html` → `/desktop`): a dedicated
  shell (sidebar pages, status strip, wide grids, the panel preview beside the
  room controls, the speaker's response curve drawn from the same biquad
  formulas, a full-height console, keys 1-7 switch pages). The controls are
  not duplicated: `scripts/build_www.py` lifts each card marked
  `<!--part:name-->` out of `app.src.html` into the `<!--@name-->` slots, and
  shares the script and stylesheet. The phone page sends wide pointer screens
  to `/desktop` unless `?m` (or its "Phone layout" link) was used.
- `net_rest.c` freed cJSON's output with libc `free()`: with the PSRAM heap in
  place that is the wrong allocator. Now `cJSON_free()`.

## 2026-11-03, morning: fade again overnight, and why the strip was being repainted whole

Kayden: "some more fade in the morning" (on the Bedside server dashboard with
the strip, VCOM -1.90 V since the afternoon before). The log explained the
mechanism: 920 paints in 12 h. The strip's clock was one text op and the
items after it were laid out from the clock's measured width; the digits are
not fixed-width, so when the minute changed the alarm and sound items shifted
a few pixels, the diff marked all three, and the refresh (one DPY_AREA over
the bounding box) was a GC16 partial over ~1100 x 124 px every minute, all
night, with a full clean refresh every 10 minutes.

- **Clock digits in fixed slots** (`clock_slots()` in ui_overlay.c, used by the
  strip, the cards and the Live page): one op per character, every digit as
  wide as the widest, so a minute tick marks one digit cell and nothing moves.
  The Live page's "in 13 h 30 min" rounds to 5 min (15 past 3 h), so that text
  changes rarely too.
- **Clock updates** (Settings > Home screen; web Display page; `clock_du`):
  the strip's partials painted two-level (DU) at night (default), always, or
  never. DU paints black and white only (no anti-aliasing on the digits) with
  no flash, and does not run the GC16 partial waveform that fades this glass.
  The card layouts keep GC16 (their grey cards would threshold to white).
- **Waveform temperature**: the board sensor runs warm, never cold, so when it
  reads below the 20 C default the glass is at least that cold and its longer
  waveform is used (`main.c`); the sensor is read again before every clean
  refresh and logged with the forced value and VCOM, so the next overnight
  report has numbers.
- VCOM -1.95 V (platformio.ini): -1.90 let the blacks drift, -2.00 darkened
  greys; the middle.

## 2026-11-03: internet radio

A **Radio** sleep sound (kind 5): `src/radio.c` streams an Icecast /
SHOUTcast MP3 station over plain TCP or TLS (its own altcp pcb, alongside the
REST client's), parses the ICY headers and interleaved metadata (`src/icy.c`,
host-tested), keeps 256 KB of compressed audio in PSRAM, decodes it on core 0
with minimp3 (`src/vendor/minimp3.h`, public domain, `MINIMP3_ONLY_MP3`) into
8 s of mono 22.05 kHz PCM (`src/pcm_resample.c`: channels averaged, a box
filter down from 44.1 / 48 kHz), and the sound engine on core 1 pulls that as
the radio bed (`rs_params_t.radio_pull`), so the tone stage, sleep timer and
dawn chorus apply as for rain. PSRAM: PCM ring at 5.6 MB, stream + decoder at
6.19 MB. Playback starts with 2 s in hand; a dead stream reconnects with
backoff (2, 5, 30 s); a 403 is retried once without a User-Agent (SomaFM
refuses generic browser-like identities but accepts the device's own).

Things learned on the bench:
- `radio_tick()` runs from `ui_service()`, so it keeps decoding during a
  dashboard download. The main loop only turns ~10 times a second, so the
  decode budget per pass is adaptive (40 ms with under 1 s decoded, 16 ms
  under 6 s, 4 ms after): at a flat 8 ms the decoder fell behind real time
  and the sound stuttered.
- minimp3 returns `frame_bytes == 0` when the window ends mid-frame; that
  means "more bytes", not "junk". Discarding the window there cost 62 KB and
  a re-sync per connection.
- The "no data for 20 s" timeout must compare signed: a packet can land
  (updating the last-data stamp) after the tick took its clock, and the
  unsigned difference wraps to huge.
- Verified: Drone Zone 128 kbps, 1.9 MB in 90 s, 3,872 frames, 836 bad bytes
  (the initial sync), 0 underruns, titles arriving; core 1 at 17%.

Presets: flash blob slot 6 (`RAD1`), seeded with five SomaFM channels, Radio
Paradise and FIP; `radio=<i>|<name>|<url>` sets one (web app, Sound card >
Stations). The chosen preset (`station`) lives in the hardware blob's spare
byte. Panel: Sound > Station (shown when the kind is Radio). HA's Sleep sound
select gained Radio. Not done: wake-to-radio, HLS/AAC stations, a station
list fetched from SomaFM's API.

## 2026-11-03, afternoon: the Radio section, and lists that scroll

- **Menu > Radio**: Playing on/off (switches the sound to Radio), *My
  stations* (the seven presets from the web app), then every SomaFM channel
  as a row; the preview shows the channel's description; the one playing
  says "Playing"; pressing a row plays it. The root row shows what is on.
- **SomaFM's list** (`src/soma.c`, host-tested): a snapshot compiled in
  (`src/soma_snapshot.c`, regenerate with `tools/soma_snapshot.py`), replaced
  by the live `api.somafm.com/channels.json` 45 s after boot and daily (the
  fetch is the REST client + cJSON, ~3 s, from the PSRAM heap; the table lives
  in the radio's PSRAM work area). Every channel streams at
  `http://ice1.somafm.com/<id>-128-mp3` (all 51 answered 200). `/api/soma`
  gives the list to the web app, whose Station picker has a SomaFM group.
  State: `station` -1 means a SomaFM channel, `soma` its id (hardware blob
  spare bytes: `rsv1[0]` = station + 2, `rsv1[1..16]` the id).
- **Lists longer than 16 rows scroll** instead of shrinking their rows: a
  window of `LIST_FIT` (9) full-height rows that moves only when the
  selection would leave it (`list_top()`, the `top` kept per stack entry).
  A step inside the window repaints two rows (DU, as before); a step that
  moves the window repaints the list (`mark_list()`). Shorter lists are
  unchanged. `s_rows` holds `ROWS_MAX` (72) rows.

## 2026-11-03, evening: the fade isolated again

- The bare `paintest` firmware reproduced both a washed-out INIT + GC16 wedge
  and progressively lighter identical partials, so the application was not the
  baseline cause. Rated VCOM, slower SPI and Waveshare's 8-bit word-by-word
  path each helped a little, but none was sufficient alone. Replacing the
  cables and moving from Mac USB to an external supply also each helped.
- **The combination produced a clean wedge:** replacement cables, external
  power, rated **-1.48 V**, and SPI **4 MHz requested / 3.75 MHz actual**.
  Those are now the build defaults. Do not connect PowerBoost and Mac USB
  together without the Schottky diode in the wiring guide.
- Nine ordinary GC16 partials still faded the Live page at that clean baseline;
  the 15-second settle refresh restored it. The Live minute clock now honours
  **Clock updates** too, using DU when two-level updates are active. The default
  is **Two-level always** for both the Live clock and the strip. Grey cards and
  other partials keep GC16 and the full clean-refresh policy. Flashed and
  verified on the glass: the next minute painted the same 143 x 266 column in
  DU (426 ms) and the column stayed clean.
- A second ED103TC2, labelled **-1.45 V**, then passed the same clean-ramp and
  clean-DU-minute checks. The build default is now **1450 mV for that installed
  second panel**; the first panel must be built with 1480 mV instead.
- `tools/flash.sh paintest` was never a valid command: the script treats its
  argument as log seconds and builds the normal image. Build with
  `pio run -e paintest` and load `.pio/build/paintest/firmware.uf2` into the
  booting slot with `picotool load -x -p <slot>`.

## 2026-11-03, evening: the new Live bento

- The replacement Live dashboard is an asymmetric six-tile bento in
  `src/ui_live.c`: Clock, dark Tonight, tall Outside with rain forecast,
  Bedroom (including humidity and A/C), Home (security and washing), and a wide
  Reminders tile (bins and next event). The 214 px clock fits its tile; body
  labels use larger black text rather than small grey type.
- **Demo data** fills realistic values without changing MQTT configuration.
  It is in panel Settings > Home screen and the web app's Home screen card,
  persists in the hardware settings blob (`rsv0` bit 5), and has API key
  `live_demo`. The currently flashed panel has it enabled.
- Home turns black for an open door or finished washing. Real values still use
  the same MQTT sources documented in `docs/live-dashboard.md`.
- Verified with the populated bento: the minute updated the clock and demo
  sound-time in DU (two areas, 140 x 266 and 451 x 50) and every tile stayed
  clean. All host tests and the firmware build passed.

## 2026-11-03, night: review of the bento, release 0.5.0

- Kimi's Live bento and panel-swap defaults reviewed before the tag: both
  firmware environments and the host tests build clean, and `pio run`
  regenerates the same web bundle (`src/www.S` sha1s), so the pages came from
  `app.src.html`. Two fixes, found by measuring the fonts on the host
  (`draw_font_w` over `src/fonts/*.c`): "No alarm" in F_XL is 398 px wide and
  its hint started 290 px in, so they overlapped; the hint now follows the
  value. The wake window used the raw `early`, so an alarm left at 0 put the
  chorus at the alarm time; it uses the 10 min default like
  `alarm_window_s()`. An unknown next event reads "--" like the other cards.
- **v0.5.0 tagged**: `release.yml` builds it, notes written by hand
  (`gh release edit v0.5.0 --notes-file`). It carries the radio, the bento,
  Demo data, the Live clock in DU and the second panel's defaults (VCOM 1450,
  SPI 3.75 MHz). Build the first panel with `-DEPD_VCOM_MV=1480`.

## 2026-11-03, late: the keys follow the page, an equaliser, Live layouts, web Radio and Buttons pages

Kayden's list after 0.5.0, built and verified on the glass over USB
(`tools/flash.sh`), with the panel driven through `/api/cmd` (`key=N`,
`menu=open`, `set=live_layout|N`) and `/frame?s=2` turned into PNGs by a
pure-Python script (no PIL on this Mac).

- **The keys follow the page.** `key_role()` in `src/ui_menu.c` decides what
  each key does on the screen that is showing, and `build_top()` draws an icon
  (or a drawn chevron, minus or plus: the icon font has none) and a word under
  each key; the orange key is framed. Dashboard: the bindings as before. Lists
  and choices: Up, Down, Select, Back. Sliders: Less, More, Done, Back.
  `local_key()` routes keys 1-3 to `local_turn()` / `local_press()` inside
  the menus (no hold wait there: `local_key_has_hold()` is false), so a key
  no longer toggles the lights from inside a menu. `/api/state`
  `inputs.labels` reports the current roles; the web key map shows the
  dashboard bindings and says what the keys do in the menus.
- **A five-band equaliser with presets** replaces the bass and treble shelves
  (`spk_dsp.h`): peaking filters at 80, 250, 800, 2500 and 7000 Hz, Q 0.9,
  -12..+12 dB; presets Flat, Warm, Bright, Voice, Night, Bass
  (`SPK_PRESETS`), "Custom" when the bands match none. API `spk_eq1..5`,
  `spk_preset` (0-5; -1 is Custom and does nothing); state `spk.eq[]`,
  `spk.preset`. Stored in `rsv1[17..22]` of the hardware blob (marker, then
  the bands); an older blob maps bass to the two low bands and treble to the
  two high ones (the bench panel's -1 / -5 became -1, 0, 0, -2, -5). Panel:
  Settings > Device > Speaker tuning (Preset, five bands, Level, ...). Web:
  the Speaker card and the desktop response curve. Tests:
  `equaliser_bands_shape_the_sound`, `presets_are_recognised`.
- **Live layouts** (Settings > Home screen > Live layout; web Home screen
  card; API `live_layout` 0-3): Bento, Big clock, Weather, Tonight, in
  `src/ui_pages.c` (the bento stays in `ui_live.c`, which exports its helpers:
  `live_val`, `fmt_temp`, `card_title`, `lv_fit`, `live_alarm`,
  `live_sound_line`, `live_home_line`). **Live colours** (`live_dark` 0-2:
  Light, Dark, Dark at night) inverts the finished layer (`layer_invert()`)
  and the status bar; the bento's Tonight card is drawn light so it reads
  dark grey after inversion. The other layouts repaint by `mark_changed()`
  over the whole body (the minute tick in DU when Clock updates says so). Key
  action `live.next` ("Next Live layout") cycles them. Blob: `rsv1[23]`,
  `rsv1[24]` (+1).
- **Web app:** Radio has its own page (desktop key 3; a phone tab): on/off,
  station, now playing, every SomaFM channel as a two-line list, the seven
  presets. The Sound card only points there when the kind is Radio. Buttons
  (desktop key 7; a phone section) holds the keys, knob and menus, key lights
  and the BOOT button; Display no longer has Controls. Pages are now 1-9.

## 2026-11-03, late: Menus Mk III

Kayden asked for the Settings menus organised better and the menus to look
better. Two mock-up rounds (artifact `2FMWGH4fjom2LK273nA5Kx`): he chose the
"middle ground" look with the tile mock-up's slider, and the regrouped tree.

- **`src/ui_menu.c` is split** (it had passed 1000 lines): `src/ui_tree.c`
  holds the tree and the row model (`node_rows`, `node_title`, `sub_node`,
  the toggle / value / choice getters and setters, `row_value`, `s_rows`,
  `s_ki`, `s_eqb`); `src/ui_alarm.c` gained the alarm list's persistence
  (`alarms_load` / `alarms_save` / `publish_alarm` / `sync_alarm_summary`);
  `ui_menu.c` keeps navigation, the keys and the page builders. The shared
  names are declared in `ui_internal.h` by file. No behaviour changed.
- **The Settings tree:** Home screen (Overlay, Shows ▸, At night, Live layout,
  Live colours, Demo data), Display (Clock updates, Screen updates, Clean
  refresh every, Waveform temperature, Refresh now), Night, Keys and knob
  (Key 1-3, Knob hold, Key lights ▸, Menus ▸), Speaker (on/off, Preset,
  Equaliser ▸ with the five bands and Level, Soften highs, Low cut, Loud
  moments, Test sound), Time and clock, Device (Software, Status, Battery
  backup, Wi-Fi setup, Restart, Reset everything). Snooze is under Alarms.
  The "MENU key" and "Tesserae gets" info rows are gone (the top bar labels
  the key; the web app shows the viewport). No list is longer than eight
  rows, so rows keep their 116 px height. New nodes `N_DISPLAY`, `N_SHOWS`,
  `N_KEYLIGHTS`, `N_MENUS`, `N_EQ` and items `S_DISPLAY` ... `S_EQ`.
- **The look:** the highlighted row is a rounded bar (radius 28) inset 16 px
  from the list's edges instead of an edge-to-edge block; `mark_rows()` marks
  from x = 12 for it. The slider page lost the 170 px icon: the number is
  drawn in `num180` with its unit beside it on the same baseline ("2 of 5",
  "+3 dB" with the plus in `ui96`, since the number font has none), the bar
  (40 px, rounded; a rounded outline while crisp) sits right under it with a tick per
  step up to twelve, the ends in `ui46`, one hint line. `mark_value()` covers
  TB_H + 90 to + 790. Lists, choices and the info panel are otherwise as
  they were. Turn counts stay on by default (no answer either way).
- **The preview did not follow the knob** (Kayden, on the glass): since the
  crisp-menus change `mark_rows()` marked only the two rows in DU, so the
  right pane only caught up with the 15 s idle clean or when a page opened;
  `/frame` renders the layers, not the glass, so captures never showed it.
  Now `PREVIEW_RECT` goes in the same DU job (as `mark_list()` already did).
  `s_settle_due` / `local_settle_tick()` have been dead since that change.
- **"The encoder button only snoozes"** (Kayden, 4 Nov): a push held past
  600 ms was a long press, and `local_back_up()` snoozed on it; a detent of
  wobble while pushing was a turn, which also snoozes. Now a long press stops
  (whatever the knob hold is bound to), and a turn while the knob is held
  (`inputs_knob_down()`) is ignored while ringing. The ring screen says
  "Press or hold the knob to stop".

## 2026-11-04: the Apple HIG pass

Kayden asked for a read of Apple's current Human Interface Guidelines against
the panel, then said build it. The HIG site is a JS app; its text is DocC JSON
at `developer.apple.com/tutorials/data/design/human-interface-guidelines/<slug>.json`
(current to 13 October 2026; the design principles came back on 8 June 2026).
The pages that bear on a knob-and-keys e-ink device: Digital Crown, Focus and
selection, Remotes, Designing for watchOS and tvOS, Layout, Typography, Icons,
Feedback, Offering help, Writing, Settings, Alerts, Scroll views, Toggles,
Widgets (StandBy, Apple HomeView), Always On. The big decisions already matched
(one detent one row, the whole row highlighted, Back on a button, a glanceable
Live page); the changes are words, feedback, defaults and two components. All
built, flashed to the bench panel and checked on the glass.

- **Words.** No row says "press to …": the line under the preview describes
  what the row does (`row_desc()` in `src/ui_tree.c`, one line per item; the
  dynamic ones carry state), and the slider's instruction line went the same
  way (the top bar already labels Less, More and Done). Choices show the
  setting's description under the option.
- **No Back rows.** Every list and choice lost its Back row: MENU is labelled
  Back on every page and a knob hold is Back. `K_BACK` stays in the enum.
- **Turn counts off by default.** The toggle stays (Keys and knob › Menus).
  Flash: `rsv0` bit 7 of the hardware blob marks the new layout, in which bit 0
  set means on; a blob without the marker reads as off (the new default).
- **Icons.** A list carries icons only when every row can have one of its own
  (Menu, Settings, Sound, Shows); the lists of facets of one thing have none.
  Row icons and tile titles use a new `icon40` (Phosphor Bold at 40 px): the
  strokes already weighed the same as Albert Sans Medium (4 px against 4.5 px,
  measured from the bitmaps), the heaviness was size, so the inline icon is
  now sized to the capitals of 46 px text, as SF Symbols are. The key icons and
  the overlay stay `icon46`. The icons' Phosphor codepoints were recovered by
  rendering every glyph of `tools/Phosphor-Bold.ttf` with Pillow and matching
  the bitmaps in `icon46.c` (gen_font.py needs Pillow: make a venv).
- **Toggles draw a switch** at the trailing edge: filled pill, knob on the
  right for on; outline, knob on the left for off; white on the highlighted bar.
- **Restart and Wi-Fi setup ask twice**: the first press arms the row ("Press
  again"), the second does it; moving off the row or leaving the list disarms
  (`s_armed`). Reset everything already asked through its choice.
- **Confirmations go where the result shows.** `confirm(icon, txt, val, bit)`
  in `src/ui_overlay.c` flashes the overlay's own item (a black pill, 3 s)
  when the strip or the cards show it (Shows bit: alarm 2, sound 4, room 8);
  otherwise the card as before (the Live page, Overlay off, the night clock,
  failures, the snooze). The pill op is always drawn, white when idle, so the
  diff marks the item and not the strip.
- **At night: Clock and alarm** (`at_night` 2, the default for a fresh panel;
  the bench keeps its stored Clock only): the strip centres the clock and the
  next alarm, the alarm in grey (black in DU). Apple Watch on its nightstand
  and iPhone in StandBy both show the next alarm beside the clock.
- **Live tiles** with no source and no value say "Not set up / Set its sources
  in the web app, Live" (the small tiles: "Set up in the web app"); Outside
  and Bedroom show "N h ago" at the title's right when the newest value in the
  tile is older than two hours (`card_title()` gained the width and a tail).
- **A scroll bar** at the list's right edge when a list shows a window of rows.
- **The ring screen** names its two ways out under the time: Snooze N min on a
  white block with a key-cap glyph (any key or a turn) and Stop on an outlined
  block with a knob glyph; the hint line went. After a snooze a card says
  "Snoozed · Rings again HH:MM".
- **Large text** (Settings › Display; API `large_text`; web Buttons card; blob
  bit 6): the menu ramp one size up (34 / 46 / 60 px, new `ui60`), rows 137 px,
  eight to a page; longer lists and choices scroll in a window of eight
  (`list_fit()`, `s_ctop`); a label that would run into its value drops to 46 px.
- **Settings › Display** is now Clock updates, Large text, Refresh now; Screen
  updates, Clean refresh every and Waveform temp moved to **Device › Panel**
  (`N_PANEL`). The gist's settings-map.md says so.
- Fonts: `src/fonts/ui60.c` and `icon40.c` (declared in `bfont.h`); flash use
  3.94 MB. `/api/state` `panel.large_text`; `set=large_text|0/1`, `at_night|0..2`.
- Capture lesson: `/frame` renders only the columns the painter is streaming
  (`it8951_stream_window`), so a capture during a partial job shows that window
  alone, and a burst of knob turns leaves jobs queued for ten seconds or more.
  Wait, or check `paint:` in the log, before trusting a capture.

Left as they were, on purpose: the night key colour (Apple tints red in
StandBy and HomeView; the agreed rule is dimmed day colours, and the firmware
default `night_col` is still Red), Live colours as a setting (the device is
the system here), and transient UI over the whole panel.

## 2026-11-04: alarm sounds, two mellower birds, and the blank flashing screen

- **Alarm sounds** (Kayden: "standard alarm sounds that play after the morning
  chorus, with the ability to preview them"). Six choices in `RS_TONE_NAMES`
  (`include/rainsynth.h`): Chorus only, Beep, Digital, Chime, Marimba, Rising.
  Synthesised in `src/rainsynth.c` (`tone_tick()`: a voice and a score per
  sound, one envelope per note, so nothing is stored), mixed at the chorus's
  volume (`bird_vol`) with the rest held back 55 % under it. `rs_params_t`
  gained `ring` (the sound) and `ring_level` (0..1; `tone` was taken by the
  rain's brightness). The ring starts at 35 % and is at full after 30 s
  (`RING_RAMP_MS`, `local_alarm_tick`); snooze and stop silence it. The
  chosen sound is `S.alarm_tone` (default Chime; ext blob `rsv1[25]` + 1);
  what plays now is `S.tone_playing` / `S.tone_level`, a preview stopping
  itself at `S.tone_until` (main.c, beside the test sound). Panel: Alarms ›
  Alarm sound; the sound under the highlight plays 350 ms after the knob
  rests (`tone_preview_soon()`), opening the list plays the current one, and
  choosing or backing out stops it. Web app: a select and a Preview button
  in the Dawn chorus card (`set=alarm_tone|N`, `set=tone_preview|N`, -1 the
  chosen one, 0 stop; state `chorus.tone`, `tone_preview_s`, `tones[]`).
  Home Assistant: an "Alarm sound" select and a "Preview alarm sound" button.
  Host test `alarm_sounds_ring_and_stop`. Checked on the glass by recording
  `GET /audio` during previews: the chime's three notes every 4 s, the four
  beeps then a second's gap, the five rising notes.
- **Bell miner and pardalote replaced** (Kayden: too sharp). The two synth
  slots are now the grey shrike-thrush (a few round pips at ~1.5 kHz, then a
  long fluting note) and the tawny frogmouth (a soft, low "oom-oom-oom" at
  ~260 Hz, the first voice in the dark, joining at 4 %). Same enum positions,
  so a saved chorus keeps its bits; names in `birds.c`, the web app's
  descriptions, the gist. Recorded auditions: 1.6 kHz and 265 Hz medians
  against the bell miner's 3 kHz.
- **The flashing screen went blank** (Kayden noticed). Since the fade work a
  full paint after a content change clears first (INIT, 2.8 s streamed plus
  1.7 s) and then refreshes (GC16): 5.5 s. `enter_usb_boot()` waited 5 s and
  the `bootsel` fail-safe alarm fired at 6 s, so the panel reset after the
  clear and before the refresh, white through the flash. Seen in the serial
  log before the reset: `refreshed (mode 0)` at 4.5 s, nothing after. Now
  `USB_BOOT_PAINT_MS` 10 s and `USB_BOOT_FAILSAFE_MS` 11 s
  (`app_internal.h`); `tools/flash.sh` already waits long enough for the
  bootloader. To watch a flash from the panel's side, log the USB serial port
  before asking for BOOTSEL (the script's tail starts after the load).

## 2026-11-04: the interface, faster

Kayden: "the next job is to speed up the interface as fast as possible". The
panel's SPI link is 3.75 MHz, so every move costs what it streams; the log
lines `paint: job ...` and `it8951: ... streamed in X ms, refreshed in Y ms`
give the numbers. Measured on the bench, before and after:

| Move | Before | After |
| --- | --- | --- |
| Knob step in a list | 824 + 449 ms | 342 + 449 ms (254 with A2, see below) |
| Knob step on a slider | 1305 + 449 ms | 154 + 449 ms |
| Open a page from a page | 2547 + 470 ms | 821 + 265 ms |
| Open a slider page | 2547 + 470 ms | 1039 + 277 ms |
| Back to the Menu | 2547 + 470 ms | 1065 + 265 ms |
| Six quick turns, no scrolling | about 7.8 s | 2.3 s in three jobs |
| Ten quick turns in the Radio list | 10 s | 3.2 s in four jobs |
| Eight detents on a slider | about 14 s | 1.2 s in three jobs |
| Idle clean refresh (INIT then GC16) | 8.1 s | 6.7 s |
| Menu from the Live page, or the dashboard back | 3.0 s / 3.3 s | unchanged |

What changed:
- **Marks are diffs.** `mark_diff()` in `ui_core.c` marks every op in one
  layer without a twin in the other, between the layer the painter was last
  handed (`P_top`, `P_body`, now exported from `ui_draw.c`) and the one built
  now. `mark_rows`, `mark_list`, `mark_value` and `mark_screen` for a menu page
  all go through `mark_menu()`; unchanged separators, dividers and key labels
  cost nothing. From the Live page the whole body is marked (`s_marked_mode`).
  Each menu mark first drops the pending marks above the status bar: they are
  stale against the same baseline, so a burst paints the row the highlight
  left and the one it is on, not the rows it passed.
- **The dirty queue** (`mark()`) merges a new rect with one it overlaps, or
  nearly touches when the join would not be mostly white; holds 24 rects
  (`MAX_DIRTY`, `PAINTER_MAX_RECTS`, `it8951_update_areas`); and when full
  merges into the rect that grows least. It never falls back to the whole
  screen (that was the burst's full-width slabs). `mark_apart()` is gone.
- **A2 for the quick steps was tried and backed out.** 250 ms a refresh
  against DU's 449, but on this panel A2 did not drive black back to white:
  Kayden saw updates stack on top of each other (the Live clock's digits, the
  strip's). DU is the default again; `quick_a2` stays as an API-only
  experiment and applies to menu screens only, never the clocks. The blob
  byte `rsv1[26]` reads 3 as on and 2 (this morning's on) as off.
- **The INIT pass streams white at 2 bits per pixel** (`init_white()` in
  `it8951.c`, 1.4 s instead of 2.8) and no longer streams the frame twice.
- **One-bit loads, experimental and off** (`onebit` 0/1/2, web Panel card,
  `it8951_set_bitmap()`): two-level jobs loaded as 8bpp at x/8 and w/8 with
  bit 2 of UP1SR+2 and BGVR 0x00F0 around the display, as Waveshare's 1bp
  refresh does. Four times fewer bytes a step if this firmware (SWv_0.1)
  honours it. Needs eyes on the glass: 1 should look the same as off, 2 is
  for an inverted result, noise means the mode is not there. Changed only
  between painter jobs (`paint_pump`).

Not done, with the numbers that justify them: a resident dashboard frame in
the controller's memory would take the return home from 3.3 s to the refresh
alone (0.8 s); SPI at 12.5 MHz (`/api/cmd?spihz=12500000`, then the
`pattern=black` and `pattern=ramp` checks and a night's watch for the fade)
would divide every stream by 3.3. Both need eyes on the glass.

**v0.6.0 tagged** (4 Nov 2026, commit 040a4c0): the HIG pass, the alarm
sounds, the two new birds, the faster menus and the flashing-screen fix.
`release.yml` built it; the notes were written by hand (`gh release edit
v0.6.0 --notes-file`). The gist's settings map and proposal were pushed
for it too. The bench panel runs the same code from USB; install the
release from Settings › Device › Software to put it on the A/B slot
properly.

## Preparing to update, phantom keys, the rain key (4 Nov 2026, after v0.6.0)

- **"Preparing to update" at once.** The second press on a release (and
  `otainstall`, the web app, the overnight check) now goes through
  `local_ota_prepare()` in `ui_overlay.c`: a loading card ("Preparing to
  update · 0.6.0 · fetching"), the radio paused if it was playing, then
  `LREQ_INSTALL` with the release index in `s_req_arg` (-1 = the newest
  stable). `main.c` flushes, waits for the painter (up to 4 s) so the card
  is on the glass, calls `radio_stop()`, then `ota_install()` blocks as
  before. "Already up to date" / "Update not started" come back through
  `local_ota_note()`.
- **Phantom keys during the flash writes.** The log showed `action:
  rain.toggle` and `lights.toggle` while the update wrote flash (the key
  matrix reads garbage while the XIP cache is off). `on_input()` discards
  every event while `ota_busy()`. Verified: an install with the radio on
  logs the pause, the progress lines and nothing else.
- **The rain key against the radio** (Kayden): key 1 only ever starts the
  sleep noise, never the radio. `S.sleep_kind` (`local.h`, blob
  `rsv1[28]`+1, JSON `rain.sleep_kind`) remembers the last non-radio kind
  chosen on the Sound page, the web app or HA. `rain.toggle`: radio
  playing → pause it, label "Stop" with the muted speaker; noise playing →
  pause it; nothing playing → switch the kind to `sleep_kind` and play.
  `state_changed()` re-marks the top bar on the home screen so the label
  follows the radio (`mark_diff` of `P_top`). The action and the key-action
  name are "Sleep noise on/off". Verified on the glass: Stop → Rain → on.

## 2026-11-18: battery reading, WiFi from the setup page, wiring docs

- **Battery showed 0% on battery** (it read 1.5 V, later 6.6 V). The
  RP2350B's ADC is GP40-47; the Pico Plus 2 W ties GP26/27/28 to GP40/41/42
  on the same pads, which is where header pins 37, 13 and 22 land through the
  adapter (all three checked live, pin 22 included). `power_init()` set up
  GP26-28 only, so GP40-42 kept their reset pull-downs. It now inits
  `ADC_BASE_PIN + 0..2` and leaves GP26-28 hi-Z with no pulls. Verified on
  the bench: 3.98 V / 80% on battery, `usb_mv` 4945 on mains, LBO 1.6-2.0 V.
  The board itself measured fine (R1, R2 99 kΩ; H1 half the battery).
- **`hw.adc_mv`** in `/api/state`: millivolts at the pin for ADC channels 0-7
  (GP40-47). Channel 3 is VSYS, 5 the BOOT button, 7 the PSRAM CS. A reading
  near 0 on all three sense lines with nothing on USB-C usually means the
  LiPo isn't plugged in.
- **WiFi from the setup page survives a reboot.** `config_seed()` applied
  `WIFI_SSID` from `secrets.h` on every boot, so a network entered on the
  setup page was overwritten straight after the restart. The secrets.h WiFi
  now only seeds a device with none stored.
- **Docs:** `docs/power-amp-board.html` (the soldered board, both sides,
  wires to the header, meter points) and `docs/amp-battery-wiring.html` (the
  header-level diagrams, with a note on what the board changed).

## 2026-12-04: lights off by default, a gentler loading animation

Released as **v0.11.0** on 4 Dec with the 3 Dec work below (the full-bleed pill,
the Home Assistant room topics and the web app's automations, the sleep sound
stopping in the wake-up window, the user guide).

The panel installed it itself from GitHub (from 0.11.0-dev4, `otainstall=0`):
the first whole update from GitHub to succeed, about 80 s, committed in slot B.
The card's percentage went back and forth on the way (20, 0, 31, 22 ...). The
panel's knob light was then switched off (`set=knob_light|0`); its key lights
were already at 0.

Kayden: "by default all leds are off ... the page animation can stay on (but be
configured) but make the animation more soothing". Simulator only.

- **Defaults**: key lights 0 (`config.c`, was 40) and the knob's ring off
  (`S.knob_light`, `inputs.c`). Defaults only: a panel with saved settings
  keeps them (Settings > Keys and knob > Key lights). A pressed key still
  lights while it is down.
- **The loading lights** (`throb_frame()` in `inputs.c`) no longer step or
  cut: each effect is a soft spot or a swell that moves continuously on an
  eased curve (scanner across and back in 3.2 s, breathe 3.6 s, wave 3 s, chase
  2.8 s a lap, twinkle a 1.8 s swell on a key every 0.7 s), the whole thing
  fades in over 0.6 s and out over 0.7 s (`s_gain`), levels are squared on the
  way to the LED, and rainbow's hue takes 9 s a turn.
- **Their own brightness**, `S.throb_lvl`: Soft 36, Medium 84, Bright 180 of
  255 (45% of that at night), no longer tied to the key lights' level. Default
  Soft. Row "Loading brightness", `set=throb_lvl|0..2`, the web app, and the
  top four bits of ext blob `rsv1[33]` (+ 1; the effect keeps the low four):
  `rsv1` has no spare byte left.
- Measured in the simulator (`/sim/status` `inputs.led` every ~30 ms): a fresh
  panel has every LED at 0; each effect peaks at its level, moves at most 6 of
  36 between samples on Soft, and is back at 0 within 0.7 s of ending. Not
  seen through the glass.

## 2026-11-26: full bleed, skip next alarm, the ten shakedown items, and why GitHub updates failed

Released as **v0.10.0**, with the dawn chorus switch and the four display fixes
below. Not installed on the panel at the time of the tag.

Installed on the panel the same afternoon (served from the Mac; slot A,
committed). On 0.10.0 the fetches from github.com that had failed 9 times of 9
all worked first time, 5 of 5, at lengths that used to fail, with no retry:
the padding works. A whole update from GitHub has not been run yet.

Kayden asked for all ten suggestions from the shakedown and a full-bleed mode
("just overlay a clock at a configurable corner"). All in the simulator and
Safari; not on the panel yet.

- **Full bleed** is overlay 4 (`OVERLAYS[4]`, after "Off" so saved values keep
  their meaning). `viewport()` gives the dashboard the whole panel; `ov_rect()`
  is a tab flush in the corner `S.bleed_corner` (0 TL, 1 TR, 2 BL, 3 BR;
  default 3; Settings > Home screen > Clock corner, shown only in full bleed;
  `set=bleed_corner|n`; ext blob `rsv1[36]` + 1), white time on black, DU when
  clock updates are two-level. It ignores Shows. Confirmations are cards
  (`confirm()` flashes an overlay item only for kinds 0 to 2). The simulator
  has no server frame, so it was seen over a blank dashboard only.
- **Skip next alarm**: `alarm_skip_toggle()` in `ui_alarm.c` sets `s_skip_min`,
  the mark the dawn chorus's stop already left, to the next ring's minute.
  `local_alarm_tick()` then starts no pre-wake and, at the minute, publishes
  `alarm_skipped` instead of ringing (a Once alarm switches itself off as if it
  had rung). Row under Alarms, action `alarm.skip` (keys), `set=alarm_skip|0/1`,
  state `chorus.skip`, a button in the web app. It is saved (ext blob
  `rsv1[37..40]`, the minute as a uint32) so the 03:10 auto-update's restart
  doesn't bring the alarm back. Run through with the simulator's clock.
- **Pre-wake says so**: the top bar's title on the Live page ("Dawn chorus ·
  press the knob to stop", or "Alarm soon" with the chorus off); on a server
  dashboard, which has no top bar, a card when it starts (it goes after 1.5 s
  like any card: a hint for someone already awake, no more).
- **The orange key stops the alarm** (`local_key()`, `key_role()`); keys 1 to 3
  and a turn still snooze.
- **Chorus off**: the Live page says "Lights 06:15" (what still happens then),
  and `rainsynth.c` no longer fades the sleep sound out when there are no birds
  to hand over to; it plays until the alarm.
- **Cards** (`build_toast()`): the layer is the card's own rectangle, so nothing
  around it is blanked. System 7's dialog keeps its margin.
- **Descriptions wrap** to two lines in the preview and the value editor
  (`wrap_c()`); `fit_line()` and its "..." are gone.
- **Test sound** reads "Off", not "Stop", when nothing plays.
- **Web app**: the Device page (phone layout) has a sticky row of jump chips and
  each heading folds its cards (remembered in the browser; the desktop Device
  page gets the chips too); selects are 46 px tall; sliders and selects without
  a label get an `aria-label` from their caption (`nameControls()`).
- **GitHub updates.** On the panel, 26 Nov, with `https=` and query strings of
  different lengths: a GET to github.com was answered every time its length was
  3 (mod 4), which makes the TLS record a multiple of 4 bytes, and never
  otherwise (16 fetches with the panel left alone while each ran: 7 of 7, and
  0 of 9; lwIP -13, nothing received, after 5 to 8 s). `bedside-<v>.bin.sha256` happens to be a good length and
  `bedside-<v>.bin` and `manifest.json` are not, which is why the check worked
  and the download never did. The same bytes sent from the Mac over TLS 1.2
  were answered at every length, and api.github.com answered the panel at every
  length, so it is something between this firmware's stack and github.com; the
  cause is NOT known. `do_request()` in `net_rest.c` now pads secure requests
  with an `X-Pad` header to the length that works, and a GET that still dies
  with nothing received is tried at the other three lengths. Unproven until it
  runs on the panel: the simulator's network is the Mac's.
- `/api/log?from=N` returns at most 10 kB from N and, first, where to read next;
  read until nothing comes back to find the end.
- The Mac was 192.168.50.71 this afternoon (a local install needs its address).

## 2026-11-26: shakedown after 0.9.0, four display fixes

Every menu list and the special screens (four Live layouts, dark, ringing,
pre-wake, on battery, large text, night, the update card) were screenshotted in
all five themes in the simulator and looked over, the web app was driven in
Safari (phone and desktop layouts: no script errors, no sideways overflow), and
`sim/tools/shakedown.py` now also sweeps `theme` 0..4, `throb`, `throb_col`,
`knob_click` and `chorus_on`. Found and fixed:

- **Instrument**: `theme_shade()` turned any light fill over 60 px into a white
  panel, so the weather layout's lightest rain bars vanished. Now only fills
  over 200 x 100 (tiles).
- **Terminal**: the ringing screen, already dark as drawn, was inverted to
  white. `layer_reset()` leaves it alone while `PHASE_RINGING`.
- **Blueprint**: the highlight's inner box clipped the label in lists with more
  than eight rows (the Dawn chorus list has 14). The inset is 5 px there.
- **Large text**: the key labels in the top bar used a font taller than the
  key's frame. They stay in the frame's font.

Not bugs, but seen: the update card clears a rectangle larger than itself; a
few preview descriptions are cut with "..." in Terminal and in large text.

## 2026-11-26: a switch for the dawn chorus

After 0.9.0. The chorus could only be stopped by switching every bird off.
`S.chorus_off` (Alarms > Dawn chorus > Dawn chorus; `set=chorus_on|0/1`; state
`chorus.on`; ext blob `rsv1[35]`, 2 = off; HA switch `chorus_on`) keeps the birds
chosen. `local_chorus_birds()` gives the synth no birds while it is off, except
in a preview; `chorus_on()` picks "Wake window" over "Dawn chorus" on the Live
page. The wake window itself (lights, the sleep sound fading out) still runs.
`ring()` uses Chime when the alarm sound is "Chorus only" and no birds will
sing, so an alarm is never silent. Checked in the simulator: the row, the API,
the saved setting; not heard through a real wake window.

## 2026-11-26: Terminal, Blueprint and Instrument themes

Released as **v0.9.0** together with the loading lights (below). The themes were
checked in the simulator only before the tag.

- **Theme numbers**: 0 Standard, 1 System 7, 2 Terminal, 3 Blueprint,
  4 Instrument (`THEME_*`, `N_THEMES` in `include/ui_internal.h`; `set=theme|0..4`;
  ext blob `rsv1[31]` as before). `sys7()`, `term()`, `blue()`, `inst()`, and
  `flat()` for the two black-and-white ones.
- **Fonts** (`tools/gen_theme_fonts.py`, needs Pillow): `src/fonts/term.c`
  (IBM Plex Mono at 0.80 of the standard size, so a fixed-width line is about
  as long) and `src/fonts/blue.c` (Barlow Condensed at 1.16, lower case drawn
  as capitals at four fifths: small capitals, so case still reads in a WiFi
  name). Each font takes the glyph codes, line height and baseline of the
  standard one it replaces. Sizes of 96 px and over are stored at half size
  and drawn doubled (`bfont_t.scale` 2; `draw_font_row` now blends a scaled
  glyph's greys). About 640 KB of glyphs for the two; the image is 4.70 MB
  of a 5.63 MB slot. Both keep the standard Phosphor icons. Instrument uses
  the standard fonts.
- **Terminal**: the pages are built as for the standard theme and each layer
  is inverted as its rows leave (`layer_t.inv`, set in `layer_reset`), with
  square corners. `live_dark_now()` is false in it (it is dark already), and
  the alarm's inverted bars therefore come out white.
- **Blueprint**: `theme_shade()` in `ui_draw.c`: a large light area is an
  outlined box, a small one is hatched (`PAT_HATCH`), a rule is a black line;
  text and lines two-level. The menu's highlight is a hatched band around
  the row, the preview and the value editor sit on `PAT_GRID`.
- **Instrument**: `layer_reset` turns a white ground into `G_GROUND` (0xD)
  and `theme_shade()` turns a large light area into a white rounded panel.
  `crisp()` and `clock_du_active()` are false in it: a two-level update
  thresholds the grey ground to white (seen in the simulator as white
  patches behind the title).
- Seen in the simulator only: Live home, root menu, Sound, a value editor.
  Not looked at in the new themes: the alarm screen, toasts and alerts, the
  setup wizard beyond its first pages, the Weather and Status pages, large
  text. The boot, setup and update screens are the standard ones.

## 2026-11-25: themes, and a System 7 one

- **Settings > Display > Theme**: Standard (as it was) or System 7. Also
  `theme` in the web app (Home screen card), `set=theme|0..1` and
  `/api/state`. Stored in the EXT blob (`rsv1[31]`, value + 1). Changing it
  repaints the whole screen with GC16.
- **How a theme works** (`src/ui_theme.c`): the pages are still written once.
  The `F_*` font macros read a per-theme table; `ui_draw.c` turns the
  standard theme's greys and rounded corners into black and white when the
  System 7 theme is on (dithers as a new op, `OP_PAT`; a large light card
  becomes a framed window with a shadow); and the builders ask for the pieces
  System 7 drew its own way (`s7_title`, `s7_checkbox`, `s7_vscroll`,
  `s7_hscroll`, `s7_dialog`, `s7_button`), each behind `sys7()`.
- **Fonts and icons** are drawn as text in `tools/sys7/` and built by
  `tools/gen_sys7.py` into `src/fonts/sys7.c` (about 43 KB). `bfont_t` gained
  `scale`: the one-bit art is stored once and drawn at 3x to 21x. Each System 7
  font has the line height and baseline of the Albert Sans one it replaces,
  which is why no layout needed two sets of coordinates.
- **Checked in the simulator**: every System 7 page (the four Live layouts,
  light and dark, menus, toggles, sliders, a scrolling list, large text, the
  confirmation card, the alarm), and the standard theme against the code
  before this change, pixel for pixel, on sixteen screens (identical).
- **Not checked**: the home overlay over a server dashboard (strip and cards),
  which needs a paired Tesserae server; and the look on the glass. The theme is
  two-level, so it should suit DU, but the 3 px dither behind the menus and
  sliders has not been seen on e-paper. The boot, setup and update screens
  (`screens.c`) and the bottom-left banner keep their own fonts in both themes.

### The same day: the panel's faces

- **Our own happy and sad Mac**: the Bedside panel itself (four keys and the
  knob along its top, its feet) with a face on its screen, 32 x 32 in
  `tools/sys7/faces32.txt`: `S7_HAPPY`, `S7_SAD`, `S7_ASLEEP`. System 7 theme
  only; `FACE(face, icon)` picks the standard theme's icon otherwise.
- **Where**: the boot screen is a "Welcome to Bedside." window with the happy
  face over a "Starting up" window holding the log; WiFi setup and the USB
  update screen are windows too, with the sad face on a black desktop when the
  saved WiFi could not be joined (`s_setup_failed`). On the cards: sad for
  "Update failed" and "Battery low", happy for "All set", asleep for night
  mode going on.
- **How**: `screens.c` asks `local_s7_screen_row()` first in `boot_row()` and
  `setup_row()`; the screen is one more layer (`L_scr`, ui_theme.c), built on
  core 0 in `paint.c`'s snapshot. `local_theme_boot()` reads the stored theme
  before the first paint, since `local_init()` runs after the boot screen is
  up. The log's window starts above `BOOT_LOG_Y`, so the log's DU repaints
  cover its lines as before.
- **Diagnostics**: `showsetup=failed` and `showsetup=updating` (commands.c)
  preview those screens. Checked in the simulator in both themes; the real
  failed-join and USB-flash paths have not been run on the device.

### The same day: the bomb dialog, and what is behind it

- **A system error now restarts the panel** (`src/crash.c`, new, device only).
  Before, a hard fault or an SDK `panic()` stopped at a breakpoint: the last
  frame stayed on the glass and the clock no longer ran. Now the handler
  writes `CRASH_MAGIC | kind` and the faulting pc into watchdog scratch 1 and
  2 and calls `watchdog_reboot()`. It replaces the SDK's weak `isr_hardfault`
  (linked as `HardFault_Handler`: the SDK renames it), and `panic()` comes to
  `crash_panic()` through `-DPICO_PANIC_FUNCTION` in platformio.ini.
- **No restart loop**: a crash within a minute of a start counts up scratch 3;
  after three in a row the handler stops at a breakpoint as before. main.c
  clears the count once a start has run for a minute.
- **At the next boot** `crash_collect()` (main.c) turns the registers into a
  line ("hard fault at 1001A2F4"; look the address up with
  `arm-none-eabi-addr2line -e firmware.elf`), logs it, and
  `local_system_error()` shows it when the boot screen goes.
- **The dialog**: `alert()` in ui_overlay.c. System 7 theme: `S7_BOMB` (an
  alarm clock with a lit fuse, the fourth drawing in `faces32.txt`), "Sorry, a
  system error occurred.", the line, the code at the bottom left and a default
  OK button; any key or the knob presses it (`alert_dismiss()` in ui_menu.c's
  inputs), and it goes by itself after 10 minutes (2 for a failed update) so
  the clock comes back. Standard theme: the ordinary card. "Update failed"
  uses it too, in place of the sad face.
- **Diagnostics**: `crash=test` restarts as after an error (both the device
  and the simulator, whose scratch registers 0 to 3 now survive its restart);
  `crash=fault` takes a real fault (device only).
- **Not run on the device**: the fault handler and the panic hook are built
  and linked (the vector table points at the handler) but no real fault has
  been taken. Run `crash=fault` once on the panel before relying on it.

### The same day: an update that would not start, its progress, release notes, the knob's click

- **What happened**: installing 0.8.0 from the panel sat on "Preparing to
  update", then the card went and nothing was installed. The panel's log
  (`/api/log`) had `rest: transport error` on the first request for the image
  and `ota: failed: download failed`; the "Update failed" card was up for 3 s
  only. The `https=` diagnostic on the panel showed the same on three of four
  requests to github.com (6 to 9 s, then the error) while GitHub's CDN
  answered every time. The same release installs in the simulator. **The cause
  on the panel is not known**; `rest: transport error` now prints lwIP's error
  code, the bytes received and the time, for the next occurrence.
- **Retries** (`fetch()` in ota.c): the manifest and each range of the image
  are tried up to four times, 1.5 s apart, going back to the release's own URL
  after two failures of a signed one. Failure reads "No answer from GitHub".
- **Failure cards stay**: `alert()` now holds its card in both themes until a
  key or the knob is pressed (2 minutes for a failed update at most).
- **Progress**: `ota_percent()` counts the range coming down as it arrives
  (`rest_sink_bytes()`), and main.c's `ui_service()`, which the download calls
  while it waits, redraws the card every 4% and pumps the painter. The card has
  a bar (`s_toast_pct`); `showota=40` previews it.
- **Release notes**: `ota_releases_fetch()` keeps each release's notes as plain
  lines (`notes_from()`: from "What's new" to the next `## ` heading, Markdown
  marks removed, 900 bytes each, in PSRAM) and the Software page shows the
  highlighted release's in the preview. A release whose body is only GitHub's
  "Full Changelog" link shows none: 0.8.0 is one. Write a "## What's new"
  section in a release's notes for the panel to have something to show.
- **Loading lights**: `inputs_set_busy()` / `inputs_throb_tick()` in
  `src/inputs.c` animate the four key LEDs (writes only, a frame every 33 ms)
  once busy has lasted 250 ms; `busy_lights()` in `src/main.c` decides busy:
  `tesserae_waiting()` (a cycle that `tesserae_kick/button/pick` asked for) or
  a paint that changes page or is full (`s_job_screen`, `s_job_full`), and only
  if there was input in the 4 s before it began. It runs before `ui_service()`'s
  re-entry guard, so it moves during nested requests too; not during an update
  (the flash writes garble the bus). Settings `throb` (effect, `THROB_*`) and
  `throb_col` (0 the keys' own, 1..9 the palette, 10 rainbow): API, web app,
  ext blob `rsv1[33..34]` (+ 1; 0 = the scanner in the keys' colours). At night
  the peak is 35%. The knob's ring is left as it is. Seen in the simulator
  (`/sim/status` `inputs.led`).
- **Knob click**: Settings > Speaker > Knob click (off by default; `knob_click`
  in the API and the web app, ext blob `rsv1[32]`). `include/click.h`: a 4 ms
  tick mixed into the speaker's output buffers at the volume, up to three for a
  fast turn. It wakes the amp when nothing is playing. The output buffers are
  93 ms each, so the tick follows the detent by about a tenth of a second on
  the device; not heard on the device yet (the simulator was run without
  sound).

## 2026-12-03: handover: the guide, the gist, and linking Home Assistant's lights and A/C

Kayden's status for the gist's open items: the battery ran about two days from
full, the final print is done, the keycaps are printed, and the dashboard pass
for reading from the pillow is validated. The gist was pushed with those, the
0.10.0 settings in the map, the rear and access cover pictures as built, and a
third file, `user-guide.md` (the repo's copy is `docs/user-guide.md`; the gist's
has one more line, the spares box picture). Still unknown in the gist's parts
table: the key switches' shop and price.

- **The gap**: the panel announced Lights and A/C entities, but nothing linked
  them to the house's own light and climate entities, and no document said how.
- **Room topics** (`ha_poll()` in `src/ha.c`): `<base>/room/lights` and
  `<base>/room/ac`, see the README's "Home Assistant: linking the lights and
  A/C". Seen in the simulator against a small test broker: nothing at connect,
  three brightness steps 0.1 s apart sent as one message, a mode, setpoint and
  fan arriving as three commands sent back as one.
- **The web app** writes the two automations (`halMount()` and after in
  `www/app.src.html`): in the Home Assistant card and in setup's Home Assistant
  step, which also lists what to do in Home Assistant first. A *Try it* row
  switches the panel's lights or A/C and shows the panel's state. The Live card
  gives the `mqtt_statestream` block.
- **Checked**: the generated YAML parses, and its templates give the right
  calls for 26 cases against a stand-in for Home Assistant (room off, on,
  unavailable, a bulb that cannot go as warm as asked, a mode the panel does
  not have). **Not run in a real Home Assistant**: paste both into one before
  relying on them.
- **Not released**: this is 0.11.0 once tagged. The guide and the gist say 0.11.0.
- **The sleep sound stops in the wake-up window with the chorus off too**
  (`rs_render()` in `src/rainsynth.c`). It used to play on until the alarm when
  no bird was there to take over; the client's brief asks for the sound to stop
  when the lights come on, 15 minutes before. It now fades out over the first
  part of the window either way. Host test
  `the_sleep_sound_stops_in_the_wake_up_window_without_birds`; not listened to.

## 2026-12-03: full bleed is a pill, not a tab

Kayden did not like the strip and the cards on a Tesserae dashboard and picked,
from six mock-ups, a small pill in a corner that grows on a key press. In the
simulator only (over a blank page and the grey test card); not on the panel.

- **At rest** (`build_bleed()` in `src/ui_overlay.c`): a black pill 104 px high,
  32 px in from the corner `S.bleed_corner`, with the time (60 px, fixed slots,
  at the pill's outer end) and before it only what applies: the sound's icon
  while it plays, the next alarm when one is set, a bulb and a snowflake while
  the lights and the A/C are on, the lost-connection icon. It follows **Shows**
  now (it used to ignore it) and **At night**. With night mode on it has a
  light edge, for a dark page.
- **After a key press** it is 128 px high for three seconds and says what the
  key did (`confirm()` goes to `pill_flash()` in full bleed, whatever the bit;
  the night key and skip-alarm go through `confirm()` now too). When a key
  caused it (`local_key_note()` from `key_run()` in `main.c`), the four keys'
  labels come up beside it, the pressed one black. In the top right corner
  they are centred on `KEY_CX`, under the keys. The knob's volume grows the
  pill without the labels.
- **A clear layer**: `layer_t.clear` makes `layer_row()` start from what the
  row already holds, so the dashboard shows around the pill's round ends and
  under the layer's unused part. The layer's rect is the most the pill ever
  covers (`BL_W` x `BL_H`), so it never moves.
- **Repaints** (`mark_ov()`): a minute's tick or a volume step is the changed
  white words only, DU when the clocks are two-level. Any other change is the
  old and new footprints together in greys. Equal op counts are not taken as
  "the same pill": rain icon + alarm has as many ops as a confirmation, and
  that painted a change of shape in DU (a black box until the next clean
  refresh).
- **The default corner is top right** now (was bottom right); a panel that has
  saved its settings keeps the corner it had. The setting is **Pill corner**
  (Settings > Home screen, and the web app's Display card).
- The dashboard should keep that corner clear: about 620 x 140 px at rest with
  an alarm showing, up to 1008 x 220 for the three seconds after a key.

## 2026-12-03: four gentle alarm sounds

Kayden found the alarm sounds too jarring. Four more, after the old ones so a
saved choice keeps its meaning (`RS_TONES` is 10): **Singing bowl** (one D4
strike, two close partials beating, ten seconds apart), **Glow** (C4 G4 C5
swelling in over 1.8 s), **Lullaby** (four falling felt-mallet notes) and
**Soft chime** (G5 then D5). Three new voices in `tone_tick()`
(`src/rainsynth.c`): `TV_BOWL`, `TV_PAD`, `TV_PLUCK`. Home Assistant's select
lists them (`src/ha.c`); the web app and the menu take the names from the
firmware. The host test covers them (audible, inside full scale, gone within a
second). **Not listened to**, on the Mac or the panel: the levels and pitches
are by the numbers only (rms about half to equal the Chime's). The default is
still Chime.

- **Glow glitched on the panel** (fine in the host test): it and Singing bowl
  took their detuned partials from `sinf()` of the note's age, an argument in
  the thousands of radians. Each such partial has its own phase now
  (`s_tn_ph2`, `s_tn_ph3`), kept inside one turn. Kayden has not yet said the
  replay was clean.
- **Blueprint: the status bar's volume always looked full.** The theme draws a
  thin grey as a black line, so the 8 px grey track was a solid bar under the
  level. `build_status()` gives Blueprint a 2 px line as the track.

## 2026-12-04: Home Assistant by token, an entity picker, tiles you can name

Kayden could not find where the Live page's tiles are set (on the desktop page
they were under Display, apart from Home Assistant), typing entity ids did
nothing without `mqtt_statestream` in Home Assistant, and he wanted to pick
entities and to link more than one light. Not released; the panel still runs
0.11.0.

- **`src/hapi.c` (new)**: Home Assistant's API with a long-lived access token,
  through `rest_call()` (new in `net_rest.c`, with `rest_busy()`). One
  `POST /api/template` every 10 s reads every chosen entity, the lights and the
  A/C; `weather.get_forecasts` every 15 min gives the high, the low and the
  hourly rain; service calls carry the panel's Lights (up to six entities:
  `light.*` dimmed, anything else through `homeassistant.turn_on/off`) and A/C
  to the room. The room's state comes back at the next poll and is taken onto
  the panel; nothing is sent at a restart. Settings: command `hapi`, flash blob
  slot 7. Its buffers are in PSRAM: main RAM is at 89 %.
- **Entity picker**: `GET /api/ha/entities?d=<domains>` on the panel (answered
  from `net_poll()`, 503 while the REST client is busy), and a sheet in the web
  app with search, names, ids and current values; several can be ticked for the
  lights.
- **Tiles**: the Bedroom, Home and Reminders titles, the four Home rows, the
  Reminders value and the event's heading can be renamed, and each Home row has
  a rule (needs you unless shut, needs you when done, only shown). `live.c`
  keeps them in blob slot 8; `ui_live.c` draws from `live_title()`,
  `live_label()` and a `watch_scan()` in place of the fixed three doors and a
  washer. The layout itself (which tile is where, and its shape) is still
  fixed.
- **Web app**: a Home Assistant page on the desktop layout (connection, lights
  and A/C, Live dashboard together); the Live card grouped by tile; the MQTT
  automations kept under "Without a token". The desktop Device page was broken
  by 0.10.0's row of jump chips landing inside its grid: the chips are for the
  phone page only now.
- **Checked**: in the simulator against a stand-in for Home Assistant
  (templates by Jinja2): tiles, forecast, calendar, lights and A/C both ways,
  a wrong token, Home Assistant going away, under the sanitizers. The three
  templates were rendered once on Kayden's real Home Assistant (read only) and
  came back right. **Not done**: a real token on the real panel, so no service
  call has reached a real light or A/C, and `color_temp_kelvin` outside a
  light's range is assumed to be clamped by Home Assistant.
- `docs/handover.pdf` (from `tools/gen_handover_pdf.py`): the speaker grille is
  the slats low on the plinth's side, and radio is not mentioned. It still
  describes 0.11.0's Home Assistant setup.
- **Battery not read after a reset.** *Reset everything* puts Battery backup
  back to off, setup never asks about it, and with it off the sense lines are
  not read at all: Kayden saw no battery reading on 4 Dec after a reset (the
  pins read 4.05 V and USB 0 V all along). The setting has three states now
  (never set, on, off by hand; `ext_blob_t.power_mon` 0, 1, 2): while it has
  never been set, `power_detect()` watches the pins and switches it on after
  15 s of a steady LiPo voltage with USB at about 5 V or 0 V. Built, not run on
  the panel; on the panel the setting was switched on through the API.
- **On the panel, 4 Dec**: installed as 0.12.0-dev1 and -dev2 from this Mac.
  With Kayden's token it connected to his Home Assistant and read the weather
  entity he picked; he said it works. The address is used as typed (dev1 added
  `:8123`, and his answers on port 80). Switching real lights and a real A/C
  from the panel has still not been tried.

## 2026-12-05: a watchdog, and a log that survives the restart

The panel was found frozen in the morning (0.12.0, the first night of polling
Home Assistant every 10 s). It had been restarted by hand before anyone looked,
and the log lived only in RAM, so **the cause is not known**. This entry is the
equipment for finding it, not the fix.

- **Watchdog** (`src/crash.c`): the chip's watchdog at 8 s, fed once a second
  from a timer interrupt (highest priority) while the main loop has turned
  within 3 minutes (`wd_beat()`). A stopped loop is restarted from the interrupt
  with the interrupted pc and lr recorded (`CRASH_HANG`); if the interrupts
  stop too, the chip's watchdog does it and only the loop's phase is known.
  `wd_stop()` goes before every restart the boot ROM times itself (the update,
  USB boot): feeding the watchdog there would put the restart off for ever.
  Restarting within a minute three times in a row leaves the watchdog off.
- **The log carries over**: `g_keep` (uninitialised RAM) holds the log's write
  position and the loop's phase; the ring is in PSRAM, which a restart does not
  clear. `log_use_psram()` continues after the old position.
- **Saved to flash**: after a fault, a hang or a watchdog restart the start-up
  copies the end of the previous run's log to 15 MB + 512 KB (8 sectors):
  `/api/crashlog`, state `crashlog` (its length), a button on the Console tab.
- **`health:`** every 10 minutes: heap, PSRAM heap, WiFi signal, battery volts.

Tried in the simulator: saving and serving the crash log (`crash=save`,
`crash=test`). The simulator has no watchdog and re-executes on a restart, so
the watchdog itself, the pc capture and the log carrying over are for the
device: `crash=test`, `crash=hang` (3 minutes) and `crash=dead` (8 seconds).

