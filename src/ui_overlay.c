/*
 * ui_overlay.c: the Mk II home overlay, toasts and the update card
 */
#include "ui_internal.h"

/* ---- Mk II home: the dashboard and one overlay ------------------------------------
 * Persistent local UI lives only in the overlay: a strip along the bottom
 * (default), cards down the left, cards along the bottom, or nothing. What it
 * leaves is the dashboard's viewport, reported to Tesserae on every heartbeat.
 * Each item is one line: an icon and a value. Live (dashboard 0) keeps its own
 * full-screen layout. */

/* The overlay in force: nothing to show means none. */
/* 4, full bleed: the dashboard has the whole glass and only a small pill sits on it, in a corner. */
int ov_kind(void) { return S.overlay == 4 ? 4 : (S.show & 0x1F) ? S.overlay : 3; }
bool ov_active(void) { return s_mode == M_HOME && S.dash_page > 0 && S.phase != PHASE_RINGING; }

static bool ov_rect(int *x, int *y, int *w, int *h)
{
    switch (ov_kind()) {
    case 0: *x = 0; *y = H - OV_STRIP_H; *w = W; *h = OV_STRIP_H; return true;
    case 1: *x = 0; *y = 0; *w = OV_LEFT_W; *h = H; return true;
    case 2: *x = 0; *y = H - OV_BOTTOM_H; *w = W; *h = OV_BOTTOM_H; return true;
    case 4:                                                /* the most the pill ever covers: grown, with the keys' labels (the layer is clear) */
        *w = BL_W; *h = BL_H; *x = (S.bleed_corner & 1) ? W - BL_INSET - BL_W : BL_INSET; *y = (S.bleed_corner & 2) ? H - BL_INSET - BL_H : BL_INSET; return true;
    default: *x = *y = *w = *h = 0; return false;
    }
}
void viewport(int *x, int *y, int *w, int *h)
{
    switch (ov_kind()) {
    case 0: *x = 0; *y = 0; *w = W; *h = H - OV_STRIP_H; break;
    case 1: *x = OV_LEFT_W; *y = 0; *w = W - OV_LEFT_W; *h = H; break;
    case 2: *x = 0; *y = 0; *w = W; *h = H - OV_BOTTOM_H; break;
    default: *x = 0; *y = 0; *w = W; *h = H; break;
    }
}
/* Everything a layer's ops cover, as one rect; false when it has none. */
static bool ops_box(const layer_t *l, int *x0, int *y0, int *x1, int *y1)
{
    for (int i = 0; i < l->n; i++) {
        int x, y, w, h; op_bbox(&l->ops[i], &x, &y, &w, &h);
        if (x < *x0) *x0 = x;
        if (y < *y0) *y0 = y;
        if (x + w > *x1) *x1 = x + w;
        if (y + h > *y1) *y1 = y + h;
    }
    return l->n > 0;
}
void mark_ov(void)
{
    int x, y, w, h; if (!ov_rect(&x, &y, &w, &h)) return;
    if (ov_kind() != 4) { mark_changed(&P_sb, &L_sb, x, y, w, h, strip_du() ? IT8951_MODE_DU : IT8951_MODE_GL16); return; }
    /* The pill: a minute's tick is the digits that changed, two-level when the
     * clocks are. A pill of another shape (an item came or went, a key press)
     * is the old pill's area and the new one's, in greys: the dashboard shows
     * again where the pill was. */
    bool same = P_sb.on && P_sb.clear && P_sb.x == L_sb.x && P_sb.y == L_sb.y && P_sb.w == L_sb.w && P_sb.h == L_sb.h;
    bool words = same && P_sb.n == L_sb.n;                /* only white words differ: the same pill (the op count alone can match by chance) */
    for (int i = 0; words && i < L_sb.n; i++) {
        const op_t *a = &P_sb.ops[i], *b = &L_sb.ops[i];
        if (a->kind != b->kind) words = false;
        else if (a->kind != OP_TEXT) words = a->g == b->g && a->border == b->border && a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
        else words = a->font == b->font && a->y == b->y && (!strcmp(a->text, b->text) ? a->g == b->g && a->x == b->x : a->g == G_WHITE && b->g == G_WHITE);
    }
    if (words) { mark_changed(&P_sb, &L_sb, x, y, w, h, strip_du() ? IT8951_MODE_DU : IT8951_MODE_GL16); return; }
    if (!same) { mark(x, y, w, h, IT8951_MODE_GL16); return; }
    int x0 = W, y0 = H, x1 = 0, y1 = 0;
    bool a = ops_box(&P_sb, &x0, &y0, &x1, &y1), b = ops_box(&L_sb, &x0, &y0, &x1, &y1);
    if (a || b) mark(x0 - 4, y0 - 4, x1 - x0 + 8, y1 - y0 + 8, IT8951_MODE_GL16);
}
/* The overlay settings changed: tell Tesserae what the dashboard has now. */
void overlay_apply(void)
{
    int x, y, w, h; viewport(&x, &y, &w, &h);
    tesserae_set_viewport(x, y, w, h);
}

void fmt_hm(char *b, size_t n, int mins)
{
    int h = mins / 60 % 24, m = mins % 60;
    if (S.clock12) snprintf(b, n, "%d:%02d", h % 12 ? h % 12 : 12, m);
    else snprintf(b, n, "%02d:%02d", h, m);
}

/* One overlay item: icon and value (and an optional dim tail), drawn from x
 * with its vertical centre at cy. Returns the x after it. */
static int ov_item(layer_t *l, int x, int cy, const char *icon, const char *val, const char *tail, uint8_t fg, uint8_t dim, const bfont_t *f)
{
    if (icon) { op_text(l, x, cy - F_IM->line_h / 2, F_IM, dim, icon); x += draw_font_w(F_IM, icon) + 18; }
    if (val && val[0]) { op_text(l, x, cy - f->line_h / 2, f, fg, val); x += draw_font_w(f, val); }
    if (tail && tail[0]) { x += 18; op_text(l, x, cy - f->line_h / 2, f, dim, tail); x += draw_font_w(f, tail); }
    return x;
}
static int ov_item_w(const ov_val_t *v, const bfont_t *f)
{
    int w = 0;
    if (v->icon) w += draw_font_w(F_IM, v->icon) + 18;
    if (v->val[0]) w += draw_font_w(f, v->val);
    if (v->tail[0]) w += 18 + draw_font_w(f, v->tail);
    return w;
}

/* The confirmation of a key press: the overlay's own item, on a black pill
 * for three seconds, instead of a card over the dashboard (the item already
 * shows the result; the pill says it just changed). */
static int      s_flash_bit;
static uint32_t s_flash_until;
static void ov_flash(int bit)
{
    s_flash_bit = bit; s_flash_until = (now_ms() + 3000u) | 1u;
    rebuild(); mark_ov();
}
bool ov_flash_tick(void)
{
    if (!s_flash_until || (int32_t)(now_ms() - s_flash_until) < 0) return false;
    s_flash_until = 0; s_flash_bit = 0;
    rebuild(); mark_ov();
    return true;
}
static bool flashing(int bit) { return s_flash_until && s_flash_bit == bit; }

/* Full bleed: the pill grows for those three seconds to say what a key did,
 * and when it was a key (not the knob, the web app or Home Assistant) the
 * four keys' labels come up beside it, the one pressed in black. */
#define PILL_BIT 0x100
static const char *s_pill_icon;
static char s_pill_txt[40], s_pill_val[44];
static int  s_pill_key = -1, s_key_now = -1;
void local_key_note(int i) { s_key_now = i; }             /* main.c: the key whose action is running, -1 after it */
static bool pill_up(void) { return flashing(PILL_BIT); }
static void pill_flash(const char *icon, const char *txt, const char *val)
{
    s_pill_icon = icon; s_pill_key = s_key_now;
    snprintf(s_pill_txt, sizeof s_pill_txt, "%s", txt ? txt : "");
    snprintf(s_pill_val, sizeof s_pill_val, "%s", val ? val : "");
    ov_flash(PILL_BIT);
}

/* The values the overlay shows, in order; returns how many (clock first when
 * shown). At night the strip keeps the clock alone, or the clock and the next
 * alarm (quiet: drawn dim, as the one thing worth a glance from the pillow). */
static int ov_values(ov_val_t *v, bool *clock, char *clk, char *clock_ampm, char *date, bool *quiet)
{
    int n = 0, wd, sec; int64_t mn;
    bool have = clock_now(&wd, &sec, &mn);
    bool solo = S.night && S.at_night == 1, alarm_only = S.night && S.at_night == 2;
    *clock = (S.show & 1) != 0; *quiet = false;
    clock_ampm[0] = 0;
    if (have) {
        int m = sec / 60;
        fmt_hm(clk, 8, m);
        if (S.clock12) snprintf(clock_ampm, 4, "%s", m < 720 ? "am" : "pm");
    } else snprintf(clk, 8, "--:--");
    { int y, mo, d, w; if (local_ymd(&y, &mo, &d, &w)) snprintf(date, 24, "%.3s %d %.3s", DAY_NAMES[w], d, MONTHS[mo - 1]); else date[0] = 0; }
    if (solo && *clock) return 0;
    if (alarm_only && *clock) { if (!(S.show & 2)) return 0; *quiet = true; }
    if (S.show & 2) {
        int ai = -1; int32_t dl = 0; next_alarm(&ai, &dl);
        v[n].icon = ICON_ALARM; v[n].tail[0] = 0; v[n].bit = 2;
        if (ai >= 0) { int h, m, on, mask, early; local_alarm_get(ai, &h, &m, &on, &mask, &early); fmt_hm(v[n].val, sizeof v[n].val, h * 60 + m); }
        else snprintf(v[n].val, sizeof v[n].val, "Off");
        n++;
        if (*quiet) return n;
    }
    if (S.show & 4) {
        v[n].icon = S.rain_on ? ICON_CLOUD_RAIN : ICON_PAUSE; v[n].bit = 4;
        snprintf(v[n].val, sizeof v[n].val, "%s", !S.rain_on ? "Paused" : S.rain_kind == RS_RADIO ? radio_station() : KINDS[S.rain_kind]);
        snprintf(v[n].tail, sizeof v[n].tail, "%d", S.vol);
        n++;
    }
    if (S.show & 8) {
        v[n].icon = S.ac_mode ? ICON_SNOWFLAKE : (S.lights_on ? ICON_LIGHTBULB : ICON_SNOWFLAKE); v[n].bit = 8;
        if (S.ac_mode) snprintf(v[n].val, sizeof v[n].val, "%d" DEG, S.sp_x2 / 2); else snprintf(v[n].val, sizeof v[n].val, "Off");
        snprintf(v[n].tail, sizeof v[n].tail, "%s", S.lights_on ? "lights" : "");
        n++;
    }
    return n;
}

/* A key press confirmed where its result shows: the overlay item flashed when
 * the overlay has one for it (bit as in Shows), else a card over the page. */
void confirm(const char *icon, const char *txt, const char *val, int ov_bit)
{
    if (ov_active() && ov_kind() == 4) { pill_flash(icon, txt, val); return; }   /* full bleed: the pill says it, whatever it shows at rest */
    if (ov_bit && ov_active() && ov_kind() < 3 && (S.show & ov_bit)) {
        bool clock_only = S.night && S.at_night == 1 && (S.show & 1);
        bool alarm_only = S.night && S.at_night == 2 && (S.show & 1) && ov_bit != 2;
        if (!clock_only && !alarm_only) { ov_flash(ov_bit); return; }
    }
    toast(icon, txt, val);
}

/* The clock, one op per character in fixed slots (every digit as wide as the
 * widest), so a minute tick changes one small op and nothing to the right of
 * the clock moves: the diff then repaints one digit cell, not the whole strip.
 * (Overnight that was a GC16 partial over most of the strip every minute.)
 * l == NULL only measures. Returns the width. */
int clock_slots(layer_t *l, int x, int y, const bfont_t *f, uint8_t g, const char *ct)
{
    int dw = 0;
    for (char d = '0'; d <= '9'; d++) { char s[2] = { d, 0 }; int w = draw_font_w(f, s); if (w > dw) dw = w; }
    int x0 = x;
    for (const char *p = ct; *p; p++) {
        char s[2] = { *p, 0 };
        int w = draw_font_w(f, s);
        bool digit = *p >= '0' && *p <= '9';
        if (l) op_text(l, digit ? x + (dw - w) / 2 : x, y, f, g, s);
        x += digit ? dw : w;
    }
    return x - x0;
}

/* Clocks painted two-level (DU): no flash, and none of the GC16 partial-refresh
 * fade; the digits are black on white, so no anti-aliasing. Settings >
 * Display > Clock updates. The card layouts keep GC16: their grey cards would
 * threshold to white. */
bool clock_du_active(void)
{
    return !inst() && (S.clock_du == 2 || (S.clock_du == 1 && S.night));   /* Instrument: its grey ground would threshold too */
}

bool strip_du(void)
{
    return (ov_kind() == 0 || ov_kind() == 4) && clock_du_active();
}

/* Full bleed. At rest: a black pill inset from its corner, with the time and,
 * before it, only what applies just now: the sound's icon while it plays, the
 * next alarm when one is set, the lights and the A/C while they are on, and
 * the lost connection. After a key press it is taller for three seconds and
 * says what the key did. The time keeps its place at the pill's outer end. */
static void build_bleed(layer_t *l, int ox, int oy, const ov_val_t *v, int n, bool clock, const char *ct, const char *ap)
{
    bool right = S.bleed_corner & 1, bottom = S.bleed_corner & 2, up = pill_up();
    const bfont_t *cf = F_ML, *tf = F_M;
    struct { const char *icon, *txt; } it[6]; int ni = 0;
    if (!up) {
        if (!net_connected()) it[ni++] = (typeof(it[0])){ ICON_WIFI_SLASH, NULL };
        for (int i = 0; i < n; i++) {
            if (v[i].bit == 4) { if (S.rain_on) it[ni++] = (typeof(it[0])){ v[i].icon, NULL }; }
            else if (v[i].bit == 2) { if (strcmp(v[i].val, "Off")) it[ni++] = (typeof(it[0])){ ICON_ALARM, v[i].val }; }
            else if (v[i].bit == 8) {
                if (S.lights_on) it[ni++] = (typeof(it[0])){ ICON_LIGHTBULB, NULL };
                if (S.ac_mode)   it[ni++] = (typeof(it[0])){ ICON_SNOWFLAKE, NULL };
            }
        }
    }
    /* the time: its slots are those of the widest, so the pill is as wide at 9:59 as at 10:00 */
    int cw = 0, ctw = 0;
    if (clock) { cw = clock_slots(NULL, 0, 0, cf, 0, "00:00"); ctw = clock_slots(NULL, 0, 0, cf, 0, ct); if (ap[0]) cw += 10 + draw_font_w(F_S, "pm"); }
    int ph = up ? BL_PILL_UP : BL_PILL_H, pad = up ? 48 : 40, body = 0;
    if (up) {
        if (s_pill_icon) body += draw_font_w(F_IM, s_pill_icon) + 20;
        body += draw_font_w(cf, s_pill_txt);
        if (s_pill_val[0]) body += 18 + draw_font_w(cf, s_pill_val);
        if (clock && 2 * pad + body + 60 + cw > BL_W) { clock = false; cw = 0; }      /* a long name: the time gives way for these seconds */
        body = (body + 63) & ~63;            /* in steps, so a volume going 9 to 10 changes its figures and nothing else */
    } else for (int i = 0; i < ni; i++) {
        body += (i ? 30 : 0) + draw_font_w(F_IM, it[i].icon);
        if (it[i].txt) body += 14 + draw_font_w(tf, it[i].txt);
    }
    if (!clock && !body) return;                                                   /* nothing to show: no pill */
    int sep = clock && body ? 60 : 0;
    int pw = 2 * pad + body + sep + cw;
    if (pw > BL_W) pw = BL_W;
    int px = right ? ox + BL_W - pw : ox, py = bottom ? oy + BL_H - ph : oy, cy = py + ph / 2;
    if (S.night) {                                          /* an edge, for a dark page at night */
        op_rrect(l, px, py, pw, ph, ph / 2, G_LIGHT);
        op_rrect(l, px + 5, py + 5, pw - 10, ph - 10, ph / 2 - 5, G_BLACK);
    } else op_rrect(l, px, py, pw, ph, ph / 2, G_BLACK);
    int x = px + pad;
    if (up) {
        if (s_pill_icon) { op_text(l, x, cy - F_IM->line_h / 2, F_IM, G_WHITE, s_pill_icon); x += draw_font_w(F_IM, s_pill_icon) + 20; }
        op_text(l, x, cy - cf->line_h / 2, cf, s_pill_val[0] ? G_LIGHT : G_WHITE, s_pill_txt); x += draw_font_w(cf, s_pill_txt);
        if (s_pill_val[0]) op_text(l, x + 18, cy - cf->line_h / 2, cf, G_WHITE, s_pill_val);
    } else for (int i = 0; i < ni; i++) {
        if (i) x += 30;
        op_text(l, x, cy - F_IM->line_h / 2, F_IM, G_WHITE, it[i].icon); x += draw_font_w(F_IM, it[i].icon);
        if (it[i].txt) { op_text(l, x + 14, cy - tf->line_h / 2, tf, G_WHITE, it[i].txt); x += 14 + draw_font_w(tf, it[i].txt); }
    }
    if (clock) {
        int cx = px + pw - pad - cw;
        if (sep) op_fill(l, cx - 32, cy - 26, 4, 52, 0x7);
        int tw = cw - (ap[0] ? 10 + draw_font_w(F_S, "pm") : 0);
        clock_slots(l, cx + tw - ctw, cy - cf->line_h / 2, cf, G_WHITE, ct);
        if (ap[0]) op_text(l, cx + tw + 10, cy + cf->line_h / 2 - F_S->line_h - 8, F_S, G_WHITE, ap);
    }
    if (!up || s_pill_key < 0) return;
    /* the keys' labels: under the keys themselves when the pill is in their corner (top right) */
    int ky = bottom ? oy : oy + BL_PILL_UP + 16, k0 = right ? ox + BL_W - (3 * BL_KEY_PITCH + BL_KEY_W) : ox;
    for (int i = 0; i < 4; i++) {
        int kx = S.bleed_corner == 1 ? KEY_CX[i] - BL_KEY_W / 2 : k0 + i * BL_KEY_PITCH;
        bool hit = i == s_pill_key;
        op_rrect(l, kx, ky, BL_KEY_W, BL_KEY_H, BL_KEY_H / 2, G_BLACK);
        if (!hit) op_rrect(l, kx + 4, ky + 4, BL_KEY_W - 8, BL_KEY_H - 8, BL_KEY_H / 2 - 4, G_WHITE);
        op_text_c(l, kx + BL_KEY_W / 2, ky + (BL_KEY_H - F_S->line_h) / 2, F_S, hit ? G_WHITE : G_BLACK, local_key_label(i));
    }
}

void build_overlay(layer_t *l)
{
    int ox, oy, ow, oh;
    if (!ov_rect(&ox, &oy, &ow, &oh)) { l->on = false; return; }
    layer_reset(l, ox, oy, ow, oh, G_WHITE);
    ov_val_t v[4]; bool clock, quiet; char ct[8], ap[4], date[24];
    int n = ov_values(v, &clock, ct, ap, date, &quiet);
    bool solo = (clock && S.night && S.at_night == 1) || quiet;   /* the night: centred, nothing else */
    bool links = (S.show & 16) || !net_connected();       /* a lost connection always shows */
    const char *wifi = net_connected() ? ICON_WIFI_HIGH : ICON_WIFI_SLASH;
    int kind = ov_kind();

    if (kind == 4) { l->clear = true; build_bleed(l, ox, oy, v, n, clock, ct, ap); return; }   /* full bleed: a pill on the dashboard */
    if (kind == 0) {                                         /* the strip */
        uint8_t dim = strip_du() ? G_BLACK : G_DARK;
        op_fill(l, 0, oy, W, 4, G_BLACK);
        int cy = oy + 4 + (OV_STRIP_H - 4) / 2, x = MARGIN;
        if (solo) {
            int tw = clock_slots(NULL, 0, 0, F_XL, 0, ct) + (ap[0] ? 12 + draw_font_w(F_M, ap) : 0);
            for (int i = 0; i < n; i++) tw += 96 + ov_item_w(&v[i], F_L);
            x = (W - tw) / 2;
        }
        if (clock) {
            x += clock_slots(l, x, cy - F_XL->line_h / 2, F_XL, G_BLACK, ct);
            if (ap[0]) { x += 12; op_text(l, x, cy - F_M->line_h / 2 + 14, F_M, dim, ap); x += draw_font_w(F_M, ap); }
            x += 96;
        }
        for (int i = 0; i < n; i++) {
            bool fl = flashing(v[i].bit);
            int w = ov_item_w(&v[i], F_L);
            op_rrect(l, x - 28, cy - 60, w + 56, 120, 60, fl ? G_BLACK : G_WHITE);   /* the pill: white (nothing) until a key press flashes it */
            ov_item(l, x, cy, v[i].icon, v[i].val, v[i].tail, fl ? G_WHITE : quiet ? dim : G_BLACK, fl ? G_WHITE : dim, F_L);
            x += w + 96;
        }
        if (links && !solo) {
            int xr = W - MARGIN;
            if (!net_connected()) { xr -= draw_font_w(F_L, "Offline"); op_text(l, xr, cy - F_L->line_h / 2, F_L, G_BLACK, "Offline"); xr -= 18; }
            xr -= draw_font_w(F_IM, wifi); op_text(l, xr, cy - F_IM->line_h / 2, F_IM, G_BLACK, wifi);
            if (ha_connected()) { xr -= 30 + draw_font_w(F_IM, ICON_HOUSE); op_text(l, xr, cy - F_IM->line_h / 2, F_IM, G_BLACK, ICON_HOUSE); }
        }
        return;
    }

    /* cards: a dark clock card, then one light card per item */
    bool left = kind == 1;
    if (left) op_fill(l, OV_LEFT_W - 4, 0, 4, H, G_LIGHT);
    else op_fill(l, 0, oy, W, 4, G_LIGHT);
    int cards = (clock ? 1 : 0) + n + (links && !solo && left ? 1 : 0);
    if (!cards) return;
    int x = OV_PAD, y = oy + OV_PAD;
    int cw = left ? OV_LEFT_W - 2 * OV_PAD : (W - 2 * OV_PAD - (cards - 1) * 26) / cards;
    int ch_clock = left ? 250 : OV_BOTTOM_H - 2 * OV_PAD, ch = left ? 136 : OV_BOTTOM_H - 2 * OV_PAD;
    if (clock) {
        op_rrect(l, x, y, cw, ch_clock, 28, G_BLACK);
        int ty = left ? y + 34 : y + (ch_clock - F_XL->line_h - 10 - F_S->line_h) / 2;
        int cw = clock_slots(l, x + 34, ty, F_XL, G_WHITE, ct);
        if (ap[0]) op_text(l, x + 44 + cw, ty + F_XL->line_h - F_M->line_h - 6, F_M, G_LIGHT, ap);
        if (date[0]) op_text(l, x + 34, ty + F_XL->line_h + 10, F_S, G_LIGHT, date);
        if (left) y += ch_clock + 26; else x += cw + 26;
    }
    for (int i = 0; i < n; i++) {
        bool fl = flashing(v[i].bit);                        /* a key press: the card goes black for three seconds */
        op_rrect(l, x, y, cw, ch, 28, fl ? G_BLACK : CARD_GREY);
        ov_item(l, x + 30, y + ch / 2, v[i].icon, v[i].val, v[i].tail, fl ? G_WHITE : quiet ? G_DARK : G_BLACK, fl ? G_LIGHT : G_DARK, F_L);
        if (left) y += ch + 26; else x += cw + 26;
    }
    if (links && !solo && left) {
        int cy = y + 50, xx = x + 30;
        op_text(l, xx, cy - F_IM->line_h / 2, F_IM, G_BLACK, wifi); xx += draw_font_w(F_IM, wifi) + 30;
        if (ha_connected()) op_text(l, xx, cy - F_IM->line_h / 2, F_IM, G_BLACK, ICON_HOUSE);
        if (!net_connected()) op_text(l, x + 30, cy + 40, F_S, G_BLACK, "Offline");
    } else if (links && !solo && !net_connected()) {
        op_text_r(l, W - OV_PAD - 20, oy + 14, F_S, G_BLACK, "Offline");
    }
}

/* ---- confirmations: a box over everything, then the screen as it was ------------
 * A key action or a volume change on the home screen says what it did for
 * 1.5 s; the dashboard underneath is repainted from the frame in PSRAM. */
static char s_toast_txt[40], s_toast_val[44], s_alert_code[40];
static const char *s_toast_icon;
static bool s_toast_alert;               /* the card up is a system error: it stays, and any key sends it away (the System 7 theme: its dialog) */
static int  s_toast_pct = -1, s_pct_next = -1;   /* a progress bar on the card, 0..100 (the update); -1: none */

static void alert_mark(uint8_t mode) { mark(ALERT_X - 32, ALERT_Y - 32, ALERT_W + 64, ALERT_H + 64, mode); }

void toast(const char *icon, const char *txt, const char *val)
{
    if (s_toast_alert) { s_toast_alert = false; alert_mark(IT8951_MODE_GL16); }   /* the dialog was larger than a card */
    s_toast_icon = icon;
    s_toast_pct = s_pct_next; s_pct_next = -1;
    snprintf(s_toast_txt, sizeof s_toast_txt, "%s", txt);
    snprintf(s_toast_val, sizeof s_toast_val, "%s", val ? val : "");
    s_toast_until = (now_ms() + 3000u) | 1u;          /* long enough to read from the pillow */
    rebuild();
    mark(TOAST_X - 32, TOAST_Y - 32, TOAST_W + 64, TOAST_H + 64, crisp() ? IT8951_MODE_DU : IT8951_MODE_GL16);
}

/* Something went wrong with the system itself. The System 7 theme has its
 * dialog for that: the bomb, "Sorry, ...", what happened, and an OK button.
 * The standard theme shows its card: the title, and the code or the line. In
 * both it stays until a key or the knob is pressed, or its time is up (this
 * is a clock, and has to become one again). */
void alert(const char *icon, const char *title, const char *s7_title, const char *line, const char *code, uint32_t std_ms, uint32_t s7_ms)
{
    if (!code) code = "";
    bool s7 = sys7();
    if (s7) toast(S7_BOMB, s7_title, line);
    else    toast(icon, title, code[0] ? code : line);
    snprintf(s_alert_code, sizeof s_alert_code, "%s", code);
    s_toast_alert = true;
    s_toast_until = (now_ms() + (s7 ? s7_ms : std_ms)) | 1u;
    rebuild();
    alert_mark(IT8951_MODE_GL16);
}

/* The card's time is up, or the dialog's button was pressed: the page under it again. */
void toast_gone(void)
{
    bool was = s_toast_alert;
    s_toast_until = 0; s_toast_alert = false;
    rebuild();
    if (was) alert_mark(IT8951_MODE_GL16);
    else mark(TOAST_X - 32, TOAST_Y - 32, TOAST_W + 64, TOAST_H + 64, IT8951_MODE_GL16);
}
/* ui_menu.c, on any key or the knob: true when that pressed the dialog's OK. */
bool alert_dismiss(void)
{
    if (!s_toast_alert || !s_toast_until) return false;
    toast_gone();
    return true;
}

void local_system_error(const char *code)
{
    alert(ICON_GEAR, "Restarted after an error", "Sorry, a system error occurred.", "Bedside restarted itself.", code, 20000u, 600000u);
}

static bool s_toast_loading;
void toast_loading(const char *title)
{
    toast(ICON_HOUSE, "Loading", title);
    s_toast_loading = true;
    s_toast_until = (now_ms() + 40000u) | 1u;            /* a first render can take a while */
}
/* An update asked for: the card goes up before anything is fetched (the
 * manifest and the download block the main loop, so nothing drawn after them
 * would show until they were done), the radio stops (the stream and the
 * download would share the link), and main.c starts the fetch once the card
 * is on the glass. */
void local_ota_prepare(int release)
{
    const ota_release_t *e = release >= 0 ? ota_release(release) : NULL;
    char v[40];
    if (e) snprintf(v, sizeof v, "%s " DOT " fetching", e->ver); else snprintf(v, sizeof v, "the newest release");
    s_pct_next = 0;
    toast(ICON_GEAR, "Preparing to update", v);
    s_toast_loading = true; s_toast_until = (now_ms() + 90000u) | 1u;   /* until the download reports, or it fails */
    if (S.rain_on && S.rain_kind == RS_RADIO) {                          /* the radio would fight the download for the link */
        S.rain_on = false; publish("set/rain", "pause");
        rebuild(); R_SBMID();
    }
    s_req_arg = release; s_req = LREQ_INSTALL;
}
/* Diagnostics ("showota=40"): the update's card at that percentage, for 20 s. */
void local_ota_preview(int pct)
{
    char v[40]; snprintf(v, sizeof v, "%s  %d%%", FW_VERSION, clampi(pct, 0, 100));
    s_pct_next = clampi(pct, 0, 100);
    toast(ICON_GEAR, "Updating", v);
    s_toast_until = (now_ms() + 20000u) | 1u;
}
void local_ota_note(const char *txt, const char *val)
{
    s_toast_loading = false; toast(ICON_GEAR, txt, val);
}

/* The update in progress: a card with the percentage; a failure says why. The
 * overnight check: 03:10 local, auto-update on, no alarm within 90 minutes. */
bool local_ota_service(void)
{
    bool drew = false;
    static int last_pct = -1; static ota_state_t last = OTA_IDLE;
    ota_state_t st = ota_state();
    if (st == OTA_DOWNLOADING || st == OTA_VERIFYING) {
        int pct = ota_percent();
        if (st == OTA_VERIFYING) pct = 100;
        if (pct >= last_pct + 4 || pct < last_pct || (pct == 100 && last_pct != 100) || st != last) {   /* a repaint every 4%, not every packet */
            char v[40]; snprintf(v, sizeof v, "%s  %d%%", ota_target_version(), pct);
            s_pct_next = pct;
            toast(ICON_GEAR, st == OTA_VERIFYING ? "Checking the update" : "Updating", v);
            drew = true;
            s_toast_loading = true; s_toast_until = (now_ms() + 120000u) | 1u;
            last_pct = pct;
        }
    } else if (st == OTA_FAILED && last != OTA_FAILED) {
        s_toast_loading = false; alert(ICON_GEAR, "Update failed", "Sorry, the update failed.", ota_error(), "", 120000u, 120000u); last_pct = -1;
        last = st; return true;
    }
    last = st;
    if (!S.auto_update || ota_busy()) return drew;
    static int done_day = -1;
    int wd, sec; int64_t mn;
    if (!clock_now(&wd, &sec, &mn) || sec / 60 != 3 * 60 + 10 || done_day == (int)(mn / 1440)) return drew;
    done_day = (int)(mn / 1440);
    int ai; int32_t dl;
    if (next_alarm(&ai, &dl) && dl >= 0 && dl < 90 * 60) { printf("ota: auto-update skipped, an alarm is due\n"); return drew; }
    local_ota_prepare(-1);
    return true;
}

/* main.c: a new frame arrived, so the loading card goes with the repaint. */
void local_frame_arrived(void)
{
    if (!s_toast_loading) return;
    s_toast_loading = false; s_toast_until = 0; rebuild();
}

/* The system error dialog: the bomb, two lines beside it, the code at the
 * bottom left and the default button at the bottom right. */
static void build_alert(layer_t *l)
{
    const int x = ALERT_X, y = ALERT_Y, w = ALERT_W, h = ALERT_H, in = 14 * U;
    layer_reset(l, x - 32, y - 32, w + 64, h + 64, G_WHITE);
    s7_dialog(l, x, y, w, h);
    op_text(l, x + in, y + 11 * U, F_IXL, G_BLACK, S7_BOMB);
    int tx = x + in + F_IXL->line_h + 12 * U;
    op_text(l, tx, y + 16 * U, F_M, G_BLACK, s_toast_txt);
    op_text(l, tx, y + 16 * U + F_M->line_h + 4 * U, F_M, G_BLACK, s_toast_val);
    const int bw = 62 * U, bh = 22 * U, bx = x + w - in - bw, by = y + h - 13 * U - bh;
    s7_button(l, bx, by, bw, bh, true);
    op_text_c(l, bx + bw / 2, by + (bh - F_M->line_h) / 2, F_M, G_BLACK, "OK");
    op_text(l, x + in, by + (bh - F_S->line_h) / 2, F_S, G_BLACK, s_alert_code);
}

void build_toast(layer_t *l)
{
    if (s_toast_alert && sys7()) { build_alert(l); return; }
    /* A rounded card: big icon on the left, the label above, the state large. */
    bool s7 = sys7();
    if (s7) layer_reset(l, TOAST_X - 32, TOAST_Y - 32, TOAST_W + 64, TOAST_H + 64, G_WHITE);
    else layer_reset(l, TOAST_X, TOAST_Y, TOAST_W, TOAST_H, G_WHITE);       /* the card alone: nothing blanked around it */                        /* System 7: an alert's double frame, the icon as it is */
    if (s7) s7_dialog(l, TOAST_X, TOAST_Y, TOAST_W, TOAST_H);
    else {
        op_rrect(l, TOAST_X, TOAST_Y, TOAST_W, TOAST_H, 44, G_BLACK);
        op_rrect(l, TOAST_X + 6, TOAST_Y + 6, TOAST_W - 12, TOAST_H - 12, 38, G_WHITE);
    }
    int cy = TOAST_Y + TOAST_H / 2, x = TOAST_X + 72;
    if (s_toast_icon) {
        if (!s7) op_circle(l, x + 105, cy, 118, CARD_GREY);
        op_text_c(l, x + 105, cy - F_IXL->line_h / 2, F_IXL, G_BLACK, s_toast_icon);
        x += 210 + 64;
    }
    int ty = cy - (F_M->line_h + 8 + F_XL->line_h) / 2;
    if (s_toast_pct >= 0) {                  /* the update: how far along, under the words */
        const int bh = 8 * U, bx = x, bw = TOAST_X + TOAST_W - 56 - x, by = TOAST_Y + TOAST_H - 52 - bh;
        int fill = (bw - 4 * U) * clampi(s_toast_pct, 0, 100) / 100;
        ty -= 34;
        if (s7) { op_frame(l, bx, by, bw, bh, U, G_BLACK); if (fill) op_fill(l, bx + 2 * U, by + 2 * U, fill, bh - 4 * U, G_BLACK); }
        else {
            op_rrect(l, bx, by, bw, bh, bh / 2, G_BLACK);
            op_rrect(l, bx + 3, by + 3, bw - 6, bh - 6, bh / 2 - 3, G_WHITE);
            if (fill >= bh - 4 * U) op_rrect(l, bx + 2 * U, by + 2 * U, fill, bh - 4 * U, (bh - 4 * U) / 2, G_BLACK);
        }
    }
    op_text(l, x, ty, F_M, DIM_G, s_toast_txt);
    const char *v = s_toast_val[0] ? s_toast_val : s_toast_txt;
    int room = TOAST_X + TOAST_W - 56 - x;
    const bfont_t *vf = draw_font_w(F_XL, v) <= room ? F_XL : draw_font_w(F_L, v) <= room ? F_L : F_M;   /* long titles */
    op_text(l, x, ty + F_M->line_h + 8, vf, G_BLACK, v);
}
