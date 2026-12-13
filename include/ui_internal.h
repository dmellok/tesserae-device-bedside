/*
 * ui_internal.h: what the ui_*.c modules share: geometry, the draw list, the state and the helpers
 */
#pragma once

#include "local.h"
#include "draw.h"
#include "bfont.h"
#include "config.h"
#include "net.h"
#include "tesserae.h"
#include "net_rest.h"
#include "birds.h"
#include "ha.h"
#include "live.h"
#include <strings.h>
#include <ctype.h>
#include "inputs.h"
#include "ota.h"
#include "icons.h"
#include "it8951.h"
#include "alarm_sched.h"
#include "audio.h"
#include "power.h"
#include "radio.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>
#include "pico/stdlib.h"

/* ---- macros ---- */

#ifndef FW_VERSION
#define FW_VERSION "0.1.0"
#endif

/* geometry */
#define W            IT8951_W
#define H            IT8951_H
#define TB_H         150                /* top bar */
#define MARGIN       67                 /* 3.6 cqw */
#define BODY_Y       TB_H
#define SB_H         130                /* status bar */
#define SB_Y         (H - SB_H)
#define MENU_W       768
#define MENU_X       ((W - MENU_W - 32) & ~15)
#define MENU_Y       (TB_H + 24)
#define COL2_X       960                /* page: list column */
#define KEY_CELL     180

/* the type ramp, from the theme in force (UI_FONTS, ui_theme.c): the standard
 * theme's Albert Sans and Phosphor icons (tools/gen_font.py), or the System 7
 * theme's pixel faces and icons (tools/gen_sys7.py). The sizes named are the
 * standard theme's; the System 7 fonts keep their line boxes. */
#define TH      (&UI_FONTS[S.theme >= 0 && S.theme < N_THEMES ? S.theme : 0])
#define F_S     (TH->s)      /* 30 px: footnotes, meta, chips */
#define F_LBL   (TH->lbl)    /* 34 px: key labels, sheet values */
#define F_M     (TH->m)      /* 46 px: date, titles, menu rows, body */
#define F_ML    (TH->ml)     /* 60 px: menu rows with large text */
#define F_L     (TH->l)      /* 72 px: overlay values */
#define F_XL    (TH->xl)     /* 96 px: big words */
#define F_NUM   (TH->num)    /* 180 px: big values */
#define F_CLOCK (TH->clock)  /* 214 px: the Live page's clock */
#define F_HUGE  (TH->huge)   /* 270 px: the alarm screen's time */
#define DEG     "\x7f"
#define DOT     "\x80"
#define F_I     (TH->i)      /* icons beside 34 px text */
#define F_IM    (TH->im)     /* icons on their own (the keys, the overlay) */
#define F_IR    (TH->ir)     /* icons inline with 46 px text: sized to its capitals, so they weigh the same */
#define F_IXL   (TH->ixl)    /* the preview's and the confirmation's large icon */

/* the System 7 theme (ui_theme.c): one of its pixels is three of the panel's */
#define U           3
#define S7_TITLE_H  (19 * U)             /* a window's title bar, with its line */
#define S7_SCROLL_W (16 * U)             /* a scroll bar */
enum { PAT_50 = 1, PAT_25, PAT_75, PAT_STRIPES,     /* OP_PAT: the greys as dither, and a title bar's lines */
       PAT_HATCH, PAT_GRID };                       /* Blueprint: a section's hatching, and the drawing's dotted grid */
/* the themes (Settings > Display > Theme, ui_theme.c) */
enum { THEME_STD, THEME_SYS7, THEME_TERM, THEME_BLUE, THEME_INST, N_THEMES };
#define G_GROUND 0xD                     /* Instrument: the ground its white panels sit on */
/* its faces (tools/sys7/faces32.txt): the panel itself, happy, sad or asleep. In F_IXL and s7_face only.
 * FACE(face, icon): the face in the System 7 theme, the standard theme's icon otherwise. */
#define S7_HAPPY    "\xc0"
#define S7_SAD      "\xc1"
#define S7_ASLEEP   "\xc2"
#define S7_BOMB     "\xc3"     /* the system error dialog's: an alarm clock with a lit fuse */
#define FACE(face, icon) (sys7() ? (face) : (icon))
enum { WIN_PLAIN, WIN_ACTIVE, WIN_DARK };           /* s7_window: no stripes; stripes and a close box; white on black */

/* the draw list */
#define MAX_OPS 180

/* toasts */
#define TOAST_W 1040
#define TOAST_H 320
#define TOAST_X (((W - TOAST_W) / 2) & ~15)
#define TOAST_Y ((H - TOAST_H) / 2)
/* the System 7 theme's system error dialog (alert(), ui_overlay.c): larger, with a button */
#define ALERT_W (444 * U)
#define ALERT_H (140 * U)
#define ALERT_X (((W - ALERT_W) / 2) & ~15)
#define ALERT_Y ((H - ALERT_H) / 2)

/* the option tables */
#define N_PAL 9
#define N_WFTEMP 9
#define N_CLEAN 6
#define N_KEYACT 19
#define N_KNOBACT 6
#define N_TZ 9

/* dirty regions and the repaint macros */
#define MAX_DIRTY 24                 /* rects per job: a page change is many small ones; merging them into few streams mostly white */
#define R_LABELS()  mark(1080, 0, W - 1080, TB_H, IT8951_MODE_GL16)       /* key labels */
#define R_TOPBAR()  mark(0, 0, W, TB_H, IT8951_MODE_GL16)
#define R_VOL()     do { if (ov_active()) mark_ov(); else mark_changed(&P_sb, &L_sb, 0, SB_Y + 5, 700, SB_H - 5, IT8951_MODE_GL16); } while (0)   /* volume and sound */
#define R_SBMID()   do { if (ov_active()) mark_ov(); else mark_changed(&P_sb, &L_sb, 0, SB_Y + 5, W, SB_H - 5, IT8951_MODE_GL16); } while (0)   /* the bar */

/* actions */
#define ACTION_COUNT ((int)(sizeof ACTIONS / sizeof ACTIONS[0]))

/* menus */
#define DIM_G   (crisp() || flat() ? G_BLACK : G_DARK)
#define LIGHT_G (crisp() || flat() ? G_BLACK : G_LIGHT)
#define MAX_ALARMS 4
#define LIST_W   (W / 2)
#define LIST_Y   (TB_H + 14)

/* the live dashboard */
#define LV_HEAD_Y    170
#define LV_HEAD_H    350
#define LV_ROW1      560
#define LV_ROW2      894
#define LV_LEFT_W    700
#define LV_RIGHT_X   760
#define LV_RIGHT_W   (W - 36 - LV_RIGHT_X)
#define LV_SMALL_W   524
#define LV_HOME_X    1308
#define LV_TILE_H    664
#define LV_SMALL_H   310
#define LV_REM_H     330

/* value sliders */
#define TRACK_X  (MARGIN + 180)
#define TRACK_W  (W - 2 * TRACK_X)

/* the home-screen overlay */
#define OV_STRIP_H   176
#define OV_LEFT_W    432
#define OV_BOTTOM_H  324
#define OV_PAD       34
#define CARD_GREY    0xD
/* full bleed: the pill's inset from its corner, the most it covers, its height at rest and after a key press, and a key's label */
#define BL_INSET     32
#define BL_W         1008
#define BL_H         (BL_PILL_UP + 16 + BL_KEY_H)
#define BL_PILL_H    104
#define BL_PILL_UP   128
#define BL_KEY_W     160
#define BL_KEY_H     76
#define BL_KEY_PITCH 168

/* quick menus and the chorus preview */
#define SETTLE_MS 450u
#define PREVIEW_RECT LIST_W + 3, TB_H + 140, W - LIST_W - 3, 560

/* the alarm clock */
#define SNOOZE_MS     ((uint32_t)S.snooze_min * 60u * 1000u)
#define RING_MAX_MS   (30u * 60u * 1000u)

/* the settings blobs */
#define SND_MAGIC 0x534E4433u   /* "SND3" */
#define SET_MAGIC  0x53455431u  /* "SET1" (read once, to migrate) */
#define SET2_MAGIC 0x53455432u  /* "SET2" */
#define EXT_MAGIC 0x31545845u   /* "EXT1" */

/* ---- types ---- */
typedef enum { OP_FILL, OP_FRAME, OP_TEXT, OP_CIRCLE, OP_RING, OP_RRECT, OP_LINE, OP_DASH, OP_PAT } op_kind_t;
typedef struct {
    uint8_t kind, g, border;
    const bfont_t *font;
    int16_t x, y, w, h;              /* circle: x,y centre, w radius; ring: h = inner colour;
                                        rrect: border = radius; line: to (x+w, y+h), border = thickness;
                                        dash: border = dash length; pat: border = PAT_*, g its ink on the opposite paper */
    char    text[96];
} op_t;
typedef struct {
    op_t ops[MAX_OPS];
    int  n;
    int  x, y, w, h;                 /* region this layer owns */
    uint8_t bg;
    bool on;
    bool inv;                        /* painted white on black (the Terminal theme): every grey to its opposite as the row leaves */
    bool clear;                      /* no ground of its own: the dashboard shows wherever no op draws (the full-bleed pill) */
} layer_t;
typedef struct { const bfont_t *s, *lbl, *m, *ml, *l, *xl, *num, *clock, *huge, *i, *im, *ir, *ixl; } ui_fonts_t;
typedef struct { const char *name; uint8_t rgb[3]; } pal_t;
typedef struct { const char *name; int32_t std_s; uint8_t dst; } tzone_t;
typedef struct { const char *id, *label; } action_t;
typedef enum { M_HOME, M_LIST, M_VALUE, M_CHOICE } mode_t_;
typedef enum { N_ROOT, N_RAIN, N_LIGHTS, N_AC, N_ALARMS, N_ALARM, N_DAYS, N_SETTINGS, N_CHORUS,
               N_HOMESCR, N_NIGHTG, N_KEYS, N_KEY, N_TIMEG, N_DEVICE, N_SOFTWARE, N_SPEAKER, N_RADIO, N_STATIONS,
               N_DISPLAY, N_SHOWS, N_KEYLIGHTS, N_MENUS, N_EQ, N_PANEL, N_WIZARD, N_COUNT } node_t;
typedef enum { K_TOGGLE, K_VALUE, K_CHOICE, K_SUB, K_INFO, K_ACTION, K_BACK } rk_t;
typedef enum {
    T_RAIN, V_RAIN_LVL, C_RAIN_KIND, C_SLEEP, C_SURFACE, C_THUNDER,
    T_LIGHTS, V_BRIGHT, C_COLOUR,
    T_AC, V_SETPOINT, C_AC_MODE, C_FAN,
    S_ALARM_ITEM, A_ADD_ALARM, S_CHORUS,            /* the alarms list */
    T_BIRD, V_BIRD_VOL, A_PREVIEW,                  /* the dawn chorus */
    C_KEYCOL, C_MENUCOL, C_NIGHTCOL, T_KNOB, C_AUTONIGHT, C_CLOCK, C_SNOOZE, A_REFRESH, A_RESTART, C_RESET,
    T_ALARM_ON, V_ALARM_TIME, S_DAYS, C_EARLY, A_DELETE_ALARM,
    T_DAY,
    C_DASH, T_NIGHT, V_KEYS, I_STATUS,
    S_RAIN, S_LIGHTS, S_AC, S_ALARMS, S_SETTINGS, R_BACK,
    /* Mk II settings groups */
    S_HOMESCR, S_NIGHTG, S_KEYS, S_KEY, S_TIMEG, S_DEVICE,
    C_OVERLAY, T_SHOW, C_ATNIGHT, I_VIEWPORT, C_NIGHTKEYS,
    C_KEY_PRESS, C_KEY_HOLD, C_KNOB_HOLD, I_MENUKEY,
    T_AUTOTIME, C_TZ, V_TIME, V_DATE, C_REFRESHMODE, C_WFTEMP, C_CLEANMIN, A_WIFISETUP,
    S_SOFTWARE, I_FWVER, A_OTACHECK, T_AUTOUPD, A_RELEASE,
    T_SPEAKER, T_POWERMON, T_TURNHINTS, T_QUICKMENU, T_SETTLEFULL, T_STOPCLEAN, T_KNOBCLICK, T_KNOBREV, T_CHORUS_ON, C_BLEEDCORNER, C_KEYHINTS, A_SKIP_ALARM, C_THROB, C_THROBCOL, C_THROBLVL,
    /* the speaker tuning page and the birds' softness */
    V_BIRD_SOFT, S_SPEAKER, V_SPK_GAIN, C_SPK_PRESET, V_SPK_EQ, C_SPK_SOFT, C_SPK_HPF, C_SPK_LIMIT, C_SPK_TEST,
    C_CLOCKDU, T_DEMO, C_STATION,
    /* the Radio section: on/off, my stations, every SomaFM channel */
    T_RADIO, S_RADIO, S_STATIONS, A_SOMA, A_STATION,
    /* the Live page's layout and colours */
    C_LIVE_LAYOUT, C_LIVE_DARK,
    /* Settings groups one level down: Display; Shows; Key lights; Menus; the Equaliser */
    S_DISPLAY, S_SHOWS, S_KEYLIGHTS, S_MENUS, S_EQ,
    /* Device > Panel (the tuning that was under Display) and Display > Large text */
    S_PANEL, T_LARGE,
    /* Alarms > Alarm sound (the choice previews as the highlight moves) */
    C_ALARM_TONE,
    /* Keys and knob > Menus > Fastest steps (A2 for the quick steps) */
    T_QUICK_A2,
    /* Display > Theme (ui_theme.c) */
    C_THEME,
    /* first-run setup (ui_wizard.c): its facts, Continue, Set up later, Finish; Device > Run setup again */
    I_WZ, A_WZ_NEXT, A_WZ_LATER, A_WZ_DONE, A_WZ_RERUN,
} item_t;

/* Lists longer than this scroll in a window of LIST_FIT rows at full height
 * instead of shrinking their rows to fit. */
#define LIST_FIT     9
#define LIST_SCROLL  17
#define ROWS_MAX     72
typedef struct { item_t id; rk_t kind; const char *label, *icon; int arg; } row_def_t;
typedef struct { int v, min, max, step; const char *lo, *hi; bool wrap; } vmeta_t;
typedef struct { const char *icon; char val[16]; char tail[8]; int bit; } ov_val_t;   /* bit: its Shows bit (2 alarm, 4 sound, 8 room) */
typedef struct {
    int8_t vol, rain_kind, rain_lvl, surface;
    uint8_t patter, wash, tone, wind, thunder, thunder_near, bird_vol, pad;
    uint16_t birds;
} snd_blob_t;
typedef struct { uint8_t key_col, menu_col, night_col, knob, auto_night, clock12, snooze, pad; } set1_blob_t;
typedef struct { uint8_t key_col, menu_col, night_col, knob, auto_night, clock12, snooze,
                 night_keys, overlay, show, at_night, tz, auto_time, refresh_mode, auto_update, pad[1]; } set_blob_t;
/* rsv0: menu flags; pad: clean_min. The speaker tuning and bird softness took
 * the first bytes of what was the gesture settings (zeros in older blobs read
 * as the defaults; bird_soft is stored + 1 so 0 means "not set yet"). */
typedef struct { uint8_t speaker, power_mon, rsv0, pad;
                 int8_t spk_gain, spk_bass, spk_treble; uint8_t spk_soft, spk_hpf, spk_limit, bird_soft_p1;
                 char rsv1[41], rec[40]; } ext_blob_t;

/* ---- inline helpers ---- */
static inline uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }

/* ---- shared variables (defined in the module named) ---- */
/* ui_alarm.c */
extern uint32_t s_ring_ms;
extern uint32_t s_snooze_until_ms;
extern int s_ring_alarm;

/* ui_api.c */
extern int s_nalarms;

/* ui_core.c */
extern const int KEY_CX[4];
extern local_state_t S;
extern char s_date[40];
extern uint32_t s_preview_start_ms;
extern uint32_t s_preview_len_ms;
extern layer_t L_top;
extern layer_t L_body;
extern layer_t L_sb;
extern layer_t L_ring;
extern uint32_t s_toast_until;
extern int s_man_days;
extern int64_t s_man_base;
extern const char *const AC_MODES[5];
extern const char *const FANS[4];
extern const char *const KINDS[6];
extern const char *const DASHES[3];
extern const pal_t PAL[9];
extern const char *PAL_NAMES[N_PAL];
extern const char *const THROBS[];
extern const char *THROB_COLS[N_PAL + 2];
extern const char *const THROB_LVLS[3];
void apply_throb(bool show);
extern const char *const AUTONIGHT[4];
extern const char *const CLOCKF[2];
extern const char *const SNOOZES[4];
extern const char *const WFTEMPS[N_WFTEMP];
extern const int WFTEMP_V[N_WFTEMP];
extern const char *const CLEANS[N_CLEAN];
extern const int CLEAN_V[N_CLEAN];
extern const char *const SOFTENS[6];
extern const char *const LOWCUTS[5];
extern const char *const PEAKS[3];
extern const char *const TESTS[5];
extern const char *const CLOCKDU[3];
extern const char *const LIVE_LAYOUTS[4];
extern const char *const LIVE_DARKS[3];
extern const int SNOOZE_V[4];
extern const char *const RESETS[2];
extern local_req_t s_req;
extern int s_req_arg;
extern const char *const OVERLAYS[5];
extern const char *const CORNERS[4];
extern const char *const ATNIGHT[3];
extern const char *const NIGHTKEYS[2];
extern const char *const REFRESHES[3];
extern const char *const KEYACT_ID[N_KEYACT];
extern const char *const KEYACT_NAME[N_KEYACT];
extern const char *const KNOBACT_ID[N_KNOBACT];
extern const char *const KNOBACT_NAME[N_KNOBACT];
extern const tzone_t TZONES[N_TZ];
extern const char *TZ_NAMES[N_TZ];
extern const char *const SURFACES[4];
extern const char *const THUNDERS[3];
extern int s_dash_sel;
extern const action_t ACTIONS[];

/* ui_live.c */
extern const char *const MONTHS[12];

/* ui_alarm.c */
extern alarm_t s_alarms[MAX_ALARMS];
extern const char *const DAY_NAMES[7];
extern int s_ai;

/* ui_tree.c */
extern const row_def_t R_T_RAIN, R_T_LIGHTS, R_T_AC, R_T_NIGHT;
extern row_def_t s_rows[ROWS_MAX];
extern int s_ki;
extern int s_eqb;

/* ui_menu.c */
extern mode_t_ s_mode;
extern int s_depth;
extern int s_rel_armed;
extern int s_armed;
extern int s_row_h;
extern int s_list_n;

/* ---- shared functions (defined in the module named) ---- */
/* ui_alarm.c */
bool clock_now(int *wday, int *sec, int64_t *minute);
bool next_alarm(int *idx, int32_t *delta_s);
int sleep_left_s(void);
int sleep_stop_min(void);             /* the minute of the day the sleep timer stops, -1 without one */
void build_ring(layer_t *l);
void chorus_preview(int seconds);
bool alarm_skipping(void);
uint32_t alarm_skip_get(void);
void alarm_skip_set(uint32_t m);
void alarm_skip_toggle(void);
void alarm_skip_desc(char *b, size_t n);
static inline bool chorus_on(void) { return !S.chorus_off && S.birds; }   /* birds will sing before an alarm */
void tone_preview(int tone, int seconds);
void tone_preview_soon(int tone);
void ring(int i);
void snooze(void);
void stop_alarm(void);
void stop_prewake(void);              /* the knob during the dawn chorus: stops it and skips that ring */

/* ui_api.c */
void ext_load(void);
void settings_load(void);
void sound_load(void);

/* ui_core.c */
const char *action_icon(const char *spec);
const char *action_name(const char *id);
const char *const *dash_opts(void);
int clampi(int v, int lo, int hi);
void alarm_txt(char *b, size_t n);
void apply_colours(void);
void dash_go(int k);
void dash_pick(int k);
void mark(int x, int y, int w, int h, uint8_t mode);
void mark_changed(const layer_t *prev, const layer_t *now, int fx, int fy, int fw, int fh, uint8_t mode);
void mark_diff(const layer_t *old, const layer_t *now, uint8_t mode);
void mark_rows(int a, int b);
void mark_list(void);
void mark_screen(void);
void mark_value(void);
void publish(const char *topic, const char *fmt, ...);
void rebuild(void);

/* ui_draw.c */
extern layer_t P_top, P_body, P_sb, P_ring;    /* the layers as last handed to the painter */
void layer_copy(layer_t *d, const layer_t *s);
void layer_render(const layer_t *l, int y, uint8_t row[IT8951_ROW_BYTES]);   /* one layer on its own */
void layer_invert(layer_t *l);
void layer_reset(layer_t *l, int x, int y, int w, int h, uint8_t bg);
void op_bbox(const op_t *o, int *x, int *y, int *w, int *h);
void op_circle(layer_t *l, int cx, int cy, int r, uint8_t g);
void op_dash(layer_t *l, int x, int y, int w, int h, int d, uint8_t g);
void op_fill(layer_t *l, int x, int y, int w, int h, uint8_t g);
void op_frame(layer_t *l, int x, int y, int w, int h, int b, uint8_t g);
void op_ring(layer_t *l, int cx, int cy, int r, int b, uint8_t g, uint8_t inner);
void op_line(layer_t *l, int x0, int y0, int x1, int y1, int t, uint8_t g);
void op_rrect(layer_t *l, int x, int y, int w, int h, int r, uint8_t g);
void op_text(layer_t *l, int x, int y, const bfont_t *f, uint8_t g, const char *t);
void op_text_c(layer_t *l, int cx, int y, const bfont_t *f, uint8_t g, const char *t);
void op_text_r(layer_t *l, int xr, int y, const bfont_t *f, uint8_t g, const char *t);
void op_pat(layer_t *l, int x, int y, int w, int h, int pat, uint8_t g);
void op_rrect_r(layer_t *l, int x, int y, int w, int h, int r, uint8_t g);   /* rounded in every theme */

/* ui_theme.c: the themes' fonts, and the System 7 theme's windows and controls */
extern const ui_fonts_t UI_FONTS[N_THEMES];
extern const char *const THEMES[N_THEMES];
bool sys7(void);
bool term(void);                 /* Terminal: white on black, fixed-width */
bool blue(void);                 /* Blueprint: line work, small capitals */
bool inst(void);                 /* Instrument: white panels on a grey ground */
bool flat(void);                 /* black and white only: System 7 and Blueprint */
void theme_set(int k);
void s7_window(layer_t *l, int x, int y, int w, int h, int style);
void s7_title(layer_t *l, int x, int y, int w, int style, const char *icon, const char *title, const char *tail);
void s7_dialog(layer_t *l, int x, int y, int w, int h);
void s7_button(layer_t *l, int x, int y, int w, int h, bool is_default);
void s7_checkbox(layer_t *l, int xr, int cy, bool on, bool selected);
void s7_vscroll(layer_t *l, int x, int y, int h, int total, int top, int shown);
void s7_hscroll(layer_t *l, int x, int y, int w, int num, int den);
void s7_corners(layer_t *l, bool top);

/* ui_live.c */
bool local_live_tick_inner(void);
bool live_dark_now(void);
void live_layout_changed(void);
const char *live_val(int slot);
bool live_is_known(int slot);
void fmt_temp(int slot, char *b, size_t n);
void fmt_word(const char *v, char *b, size_t n);
const bfont_t *lv_fit(const char *t, int w, const bfont_t *a, const bfont_t *b, const bfont_t *c);
void card_title(layer_t *l, int x, int y, int w, const char *icon, const char *label, bool dark, const char *tail);
bool live_alarm(int *h, int *m, int *early, int32_t *delta);
int live_sunrise_today(int alarm_min);
void live_sound_line(char *b, size_t n);
int  live_stop_min(int sec);          /* sleep_stop_min(), or the demo's (5 h from sec) */
void live_home_line(char *b, size_t n, bool *attention);
/* ui_pages.c: the other Live layouts */
void build_live_clock(layer_t *l);
void build_live_weather(layer_t *l);
void build_live_tonight(layer_t *l);
bool local_ymd(int *y, int *m, int *d, int *wd);
bool numeric(const char *t);
int32_t tz_offset_at(int64_t utc);
int64_t utc_now(void);
void build_live(layer_t *l);
void build_status(layer_t *l, bool inv);
void manual_start(void);

/* ui_alarm.c (the list) */
void alarm_days_txt(const alarm_t *a, char *b, size_t n);
void alarm_deleted(int i);                /* before alarm i is removed: its snooze goes, later indices shift */
void alarms_load(void);
void alarms_save(void);
void publish_alarm(int i);
void sync_alarm_summary(void);

/* ui_tree.c */
int node_rows(node_t nd, row_def_t *r);
const char *node_title(node_t nd);
node_t sub_node(item_t id);
bool toggle_get(const row_def_t *r);
void toggle_flip(const row_def_t *r);
vmeta_t value_meta(item_t id);
void value_text(item_t id, char *b, size_t n);
void value_step(item_t id, int d, int accel);
int choice_opts(item_t id, const char *const **o);
int choice_get(item_t id);
void choice_set(item_t id, int k);
const char *radio_name(void);
void row_value(const row_def_t *r, char *b, size_t n);
void row_desc(const row_def_t *r, char *b, size_t n);

/* ui_menu.c */
bool crisp(void);
const bfont_t *mf_s(void);
const bfont_t *mf_lbl(void);
const bfont_t *mf_m(void);
void build_choice(layer_t *l);
void build_list(layer_t *l);
void build_top(layer_t *l, bool inv);
void build_value(layer_t *l);
void go_home(void);
void state_changed(void);
void volume(int d);

/* ui_wizard.c: first-run setup (the steps and their words; ui_menu.c navigates) */
#define WZ_STEPS 7
const char *wizard_title(void);
const char *wizard_heading(void);
const char *wizard_icon(void);
void wizard_intro(char *b, size_t n);
int  wizard_rows(row_def_t *r);
int  wizard_default_sel(void);
void wizard_row_value(const row_def_t *r, char *b, size_t n);
void wizard_row_desc(const row_def_t *r, char *b, size_t n);
bool wizard_changed(void);
/* ui_menu.c: the wizard on screen */
bool wizard_showing(void);
void wizard_open(void);
void wizard_goto(int step);
void wizard_finish(void);

/* ui_overlay.c */
bool ov_active(void);
int ov_kind(void);
void build_overlay(layer_t *l);
void build_toast(layer_t *l);
void fmt_hm(char *b, size_t n, int mins);
void mark_ov(void);
bool clock_du_active(void);
bool strip_du(void);
int clock_slots(layer_t *l, int x, int y, const bfont_t *f, uint8_t g, const char *ct);
void overlay_apply(void);
void toast(const char *icon, const char *txt, const char *val);
void confirm(const char *icon, const char *txt, const char *val, int ov_bit);
bool ov_flash_tick(void);
void toast_loading(const char *title);
void alert(const char *icon, const char *title, const char *s7_title, const char *line, const char *code, uint32_t std_ms, uint32_t s7_ms);
bool alert_dismiss(void);
void toast_gone(void);
void viewport(int *x, int *y, int *w, int *h);
