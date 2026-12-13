/*
 * local.h: the device-drawn UI, after the proposal's interactive mock-up.
 *
 * Layers over the server frame, all composited per row with no frame buffer:
 *   top bar   date (from the server's local_time), page context, battery /
 *             night chips, and the four key labels hanging under the keys
 *   sheet     the menu and the Dashboards picker, on the right
 *   pages     AC, Lights, Sound, Alarm, Weather, Status, Keys: the body below
 *             the top bar, drawn by the device so they respond instantly
 *   volume    a bar along the bottom while the knob sets the volume
 *   ring      the alarm screen, inverted, over everything
 *
 * Input grammar (mock-up): knob turn moves / adjusts, press selects or opens
 * the menu, hold goes back. Keys on the home screen run their bindings (main.c);
 * on a page they become that page's own actions; while the alarm rings they
 * are Snooze / Snooze / Snooze / Stop.
 *
 * Local state (alarm, rain, lights, AC, volume, night, power) lives here with
 * sample values until the MQTT topics land (Phase 3); every change is logged
 * as the topic it will publish.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "it8951.h"

typedef enum {
    SCR_HOME = 0, SCR_MENU, SCR_RAIN, SCR_LIGHTS, SCR_AC, SCR_ALARM, SCR_SETTINGS, SCR_COUNT
} screen_t;

typedef enum { PHASE_IDLE = 0, PHASE_PREWAKE, PHASE_RINGING } alarm_phase_t;

typedef struct {
    int  alarm_h, alarm_m; bool alarm_on; uint8_t days[7]; int offset_min; alarm_phase_t phase;
    bool rain_on; int rain_lvl; int rain_kind; int sleep_min;        /* kind 0 rain 1 ocean 2 brown */
    int  sleep_kind;                   /* the last sleep noise chosen (never Radio): what the rain key starts */
    bool lights_on; int bright; int light_mode;                       /* mode 0 warm 1 night */
    int  ac_mode; int sp_x2; int room_x10; int fan;                   /* mode 0 off 1 heat 2 fan 3 cool 4 dry */
    int  vol;
    bool night, on_battery; int batt_pct;
    int  dash_page; int dash_count;                                   /* server dashboards (rotation steps) */
    /* rain shaping (rainsynth.h), 0..100 unless noted */
    int  patter, wash, tone, wind, surface, thunder, thunder_near;     /* surface 0 open 1 leaves 2 roof 3 window */
    uint32_t strike;                                                  /* bumped to roll thunder now */
    /* the dawn chorus (birds.h): which species, its own volume, how built up it is */
    uint16_t birds; int bird_vol; float chorus; uint32_t audition; int audition_bird;
    float wake_fade;                                                  /* the sleep sound's level as it fades out ahead of an alarm (alarm_sched.h): 1 otherwise */
    int  bird_soft;                                                   /* 0 natural .. 100 soft (rainsynth.h) */
    int  station;                                                     /* the radio preset playing when the kind is Radio (radio.h); -1: the SomaFM channel in soma */
    char soma[16];                                                    /* that channel's id (soma.h) */
    /* panel settings: key colours (palette index), knob light, auto night (0 off,
     * 1..3: from 21/22/23:00 to 07:00), 12-hour clock, snooze length */
    int  key_col, menu_col, night_col; bool knob_light; int auto_night; bool clock12; int snooze_min;
    /* Mk II: keys at night (0 dim, 1 off); the home overlay (0 strip, 1 cards
     * left, 2 cards bottom, 3 off), which items it shows (bit 0 clock, 1 alarm,
     * 2 sound, 3 room, 4 connection), at night (0 same, 1 clock only, 2 the
     * clock and the next alarm); the time zone (0 = from Tesserae, else a
     * TZONES index) and automatic time */
    int  night_keys, overlay, show, at_night, tz; bool auto_time;
    int  clock_du;                     /* the strip's clock: 0 full quality (GC16), 1 two-level at night, 2 two-level always (DU: no flash, no partial-refresh fade) */
    bool live_demo;                    /* show realistic sample values on the Live dashboard, not MQTT placeholders */
    int  live_layout;                  /* the Live page: 0 bento, 1 clock, 2 weather, 3 tonight */
    int  live_dark;                    /* Live colours: 0 light, 1 dark, 2 dark at night */
    /* screen updates: 0 fast (partial, a full refresh once input settles),
     * 1 clean (every change with GC16, just its area), 2 full (every change
     * repaints the whole screen with GC16) */
    int  refresh_mode;
    int  wf_temp;                      /* waveform temperature forced on the controller, C; 0 = the firmware default (20) */
    bool turn_hints;                   /* menus: the turns needed to reach each row, beside it */
    bool large_text;                   /* menus: one size up (60 px rows, 8 to a page) */
    int  theme;                        /* how the panel's own pages look: 0 standard, 1 System 7, 2 Terminal, 3 Blueprint, 4 Instrument (ui_theme.c) */
    bool quick_menus;                  /* menus: knob steps paint black-and-white (fast), full quality once the knob rests */
    bool quick_a2;                     /* ...with the A2 waveform in the menus (API quick_a2, experiments only): faster, but on this panel it left old ink under new */
    int  load_1bpp;                    /* two-level loads one bit per pixel: 0 off, 1 on, 2 on with the bits inverted (experimental, it8951.h) */
    int  clean_min;                    /* a full clean refresh this many minutes after partials while idle (default 10) */
    int  wiz;                          /* first-run setup: the step showing (ui_wizard.c), -1 when it is not running */
    bool knob_rev;                     /* the knob counts the other way round (default off) */
    bool knob_click;                   /* a tick from the speaker for each detent of the knob (default off) */
    int  throb;                        /* the loading lights' effect (inputs.h THROB_*; default the scanner) */
    int  bleed_corner;                 /* full bleed: the corner its pill sits in (0 top left, 1 top right, 2 bottom left, 3 bottom right) */
    int  key_hints;                    /* how a key's hold action shows beside its press action in the top bar: 0 off, 1 slash, 2 corner, 3 corner tab, 4 split key, 5 two rows */
    bool chorus_off;                   /* the dawn chorus switched off as a whole (the birds chosen are kept) */
    int  throb_lvl;                    /* ...and brightness: 0 soft, 1 medium, 2 bright */
    int  throb_col;                    /* ...and colour: 0 the keys' own, 1..palette, palette + 1 rainbow */
    bool stop_clean;                   /* a full clean refresh ~15 s after the user stops (knob, keys, web app) (default on) */
    bool settle_full;                  /* ...and that full-quality pass repaints the whole screen (INIT + GC16) rather than the list */
    bool auto_update;                  /* install the newest stable release overnight */
    /* hardware: play through the speaker; read the PowerBoost (battery backup
     * fitted); and which stored file the Recording sound plays ("" = the
     * first sound file) */
    bool speaker, power_mon;
    bool power_off;                    /* Battery backup switched off by hand: not to be found again by itself */
    char rec[40];
    /* speaker tuning (spk_dsp.h): level trim and shelves in dB, soften and
     * low-cut as table indexes, how loud moments are held; and the test sound
     * (0 none, 1 pink, 2 1 kHz, 3 100 Hz, 4 sweep), which stops itself */
    int  spk_gain, spk_eq[5], spk_soft, spk_hpf, spk_limit;    /* spk_eq: SPK_EQ_BANDS, dB per band */
    int  test; uint32_t test_until;
    /* the alarm sound (rainsynth.h RS_TONE_NAMES): the one chosen; the one
     * playing now (the ring, or a preview that stops itself at tone_until)
     * and how loud, 0..1 (the ring starts gently) */
    int  alarm_tone; int tone_playing; float tone_level; uint32_t tone_until;
} local_state_t;

/* How much of the panel a repaint needs, and which waveform suits it. */
typedef struct { int x, y, w, h; uint8_t mode; bool full; } local_dirty_t;

void local_init(void);
/* The theme (ui_theme.c). local_theme_boot() reads the stored one before the
 * first paint (local_init() comes after the boot screen is up). In the System
 * 7 theme the boot, setup and update screens are drawn its way: the caller
 * builds the screen on core 0 whenever it is about to be painted, and its row
 * function asks local_s7_screen_row() first, which is false when the standard
 * screen should be drawn. */
void local_theme_boot(void);
/* The last run ended in a system error and the panel restarted itself: say so
 * (the System 7 theme's bomb dialog; a card in the standard theme). */
void local_system_error(const char *code);
void local_s7_boot(const char *sub, const char *lines, int n, int stride);
void local_s7_setup(bool updating, const char *ssid, const char *why, const char *fw, bool failed);
void local_s7_screen_off(void);
bool local_s7_screen_row(int y, uint8_t row[IT8951_ROW_BYTES]);
/* The PowerBoost's readings (power.h), when battery backup is fitted. */
void local_power(bool on_battery, int pct, bool low);
local_state_t *local_state(void);
screen_t       local_screen(void);
const char    *local_screen_name(screen_t s);

/* Composite the local layers onto one panel row (call after the content). */
void local_overlay_row(int y, uint8_t row[IT8951_ROW_BYTES]);

/* Inputs. Each returns true when the local UI consumed the event; the caller
 * then calls local_take_dirty() and repaints that region. */
bool local_turn(int dir);
bool local_press(void);
bool local_back(void);
/* Back one level, but nothing on the home screen (the knob's hold). */
bool local_back_up(void);
/* A new dashboard frame arrived: the "Loading" card of a pick goes. */
void local_frame_arrived(void);
/* main.c, every loop: the update's progress card, and the overnight check. */
void local_ota_preview(int pct);
bool local_ota_service(void);            /* true when it drew: flush */
/* Screen updates setting (see local_state_t.refresh_mode). */
int  local_refresh_mode(void);
bool local_key(int i, bool hold);
/* True when key i also has a hold action on the current screen. */
bool local_key_has_hold(int i);
bool local_open(screen_t s);
bool local_action(const char *id);     /* "open.ac", "rain.toggle", "vol.up" ... */
void local_set_dirty_full(void);       /* after the content underneath changed */

/* Timers (volume banner expiry). Returns true when a repaint is due. */
bool local_tick(void);
/* The live dashboard (dashboard 0, drawn here): true while it is the chosen
 * dashboard; the tick takes new values and marks what to repaint (true when
 * a repaint is due). */
bool local_live_active(void);
/* Things only main.c can do, asked for from the settings: */
typedef enum { LREQ_NONE, LREQ_REFRESH, LREQ_RESTART, LREQ_RESET, LREQ_SETUP, LREQ_INSTALL } local_req_t;
local_req_t local_take_request(void);
int  local_request_arg(void);                     /* LREQ_INSTALL: the release index, -1 for the newest stable */
/* An update asked for (the panel's Software page, the web app, the overnight
 * check): says "Preparing to update" at once, stops the radio, and asks main.c
 * (LREQ_INSTALL) to fetch and install once the message is on the glass. */
void local_ota_prepare(int release);
void local_ota_note(const char *txt, const char *val);   /* a card about the update that stays until the next one */
/* Palette names for the key colours (for the web app / HA). */
int         local_palette_count(void);
const char *local_palette_name(int i);
bool local_live_tick(void);
void local_wizard_boot(void);          /* boot is over: setup if it is running */
bool local_wizard_tick(void);          /* setup showing: redraw when pairing etc. changed */

/* Pop the next dirty rectangle (several small ones per change, not a union).
 * Returns false when none are left. */
bool local_take_dirty(local_dirty_t *out);
/* Bumped on every screen change, so input made while the screen was changing
 * can be told apart and dropped (main.c). */
uint32_t local_epoch(void);

/* The action table (ids + labels) the pages and the web UI pick from. */
int         local_action_count(void);
const char *local_action_id(int i);
const char *local_action_name(int i);

/* Label for key i as the top bar shows it right now ("" = none). */
const char *local_key_label(int i);
void local_key_note(int i);            /* the key whose action is about to run (-1: none), for the full-bleed pill's key labels */
/* Label derived from a binding spec on the home screen ("Rain off" ...). */
const char *local_label_for_action(const char *spec);

/* Server local time, ISO 8601 ("2026-10-29T15:37:34+11:00"), for the date. */
void local_set_time(const char *iso);
/* Scenario hooks (serial / web): "ring", "prewake", "stop", "power", "mains". */
bool local_scenario(const char *name);

/* Direct control for the web app: set=<key>|<value> (see local.c). */
bool   local_set(const char *key, const char *val);
/* Device-side state as a JSON object, for /api/state. */
size_t local_state_json(char *b, size_t cap);

/* Panel painting from core 1: freeze the layers, then render rows from the
 * frozen copy (see painter.h). */
/* Run the sleep timer; returns the sound's fade (1 = full, falls to 0 over
 * the last minute). Sets *changed when it turned the sound off. */
float local_sleep_tick(bool *changed);
/* The alarm clock: runs the wake window (the chorus builds), rings, snoozes
 * and previews. Updates S.chorus; sets *changed when the panel needs a repaint. */
void  local_alarm_tick(bool *changed);
/* The birds that sing in the chorus now: none while it is switched off, except in a preview. */
uint16_t local_chorus_birds(void);
/* The knob has rested on a menu row: repaint the list and preview in full quality. True = flush. */
bool  local_settle_tick(void);
/* Save the sound settings a few seconds after they stop changing. */
void  local_persist_tick(void);
/* Read-only views (ha.c). */
int   local_alarm_count(void);
bool  local_alarm_get(int i, int *h, int *m, int *on, int *mask, int *early);
const char *local_dash_name(int i);
int   local_dash_count(void);


void local_snapshot(void);
void local_snapshot_row(int y, uint8_t row[IT8951_ROW_BYTES]);
void local_mark_area(int x, int y, int w, int h, uint8_t mode);
