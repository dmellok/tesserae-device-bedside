/*
 * ui_draw.c: the draw list: ops, text and shapes, and rendering a layer row by row
 */
#include "ui_internal.h"

/* ---- draw list ------------------------------------------------------------ */

void layer_reset(layer_t *l, int x, int y, int w, int h, uint8_t bg)
{
    l->n = 0; l->x = x; l->y = y; l->w = w; l->h = h; l->bg = bg; l->on = true; l->clear = false;
    l->inv = term() && S.phase != PHASE_RINGING;   /* the alarm's screen is dark as drawn */
    if (inst() && bg == G_WHITE) l->bg = G_GROUND;
}

static op_t *op_new(layer_t *l)
{
    if (l->n >= MAX_OPS) return &l->ops[MAX_OPS - 1];
    op_t *o = &l->ops[l->n++];
    memset(o, 0, sizeof *o);
    return o;
}

/* The System 7 theme is black and white. The pages are written once, with the
 * standard theme's greys, and the ops turn those into what that screen had:
 * text and lines to black or white; a large light area (a card) to a window,
 * white with a frame and a shadow; other greys to a dither; rounded corners
 * square. The theme's own drawing (ui_theme.c) asks for black and white, which
 * pass through as they are. */
static uint8_t two(uint8_t g) { return g >= 8 ? G_WHITE : G_BLACK; }
static uint8_t ink(uint8_t g) { return g == G_WHITE ? G_WHITE : G_BLACK; }
static void fill_raw(layer_t *l, int x, int y, int w, int h, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_FILL; o->x = x; o->y = y; o->w = w; o->h = h; o->g = g; }
static bool s7_shade(layer_t *l, int x, int y, int w, int h, uint8_t g)
{
    if (!sys7() || g == G_BLACK || g == G_WHITE) return false;
    if (w <= 8 || h <= 8) {                              /* a rule or a thin track: dotted for the light ones */
        if (g >= 8) op_pat(l, x, y, w, h, PAT_50, G_BLACK); else fill_raw(l, x, y, w, h, G_BLACK);
    }
    else if (g >= 0xC && w > 60 && h > 60) s7_window(l, x, y, w, h, WIN_PLAIN);
    else if (g < 4) fill_raw(l, x, y, w, h, G_BLACK);
    else op_pat(l, x, y, w, h, g >= 0xC ? PAT_25 : g >= 8 ? PAT_50 : PAT_75, G_BLACK);
    return true;
}

/* Blueprint is line work: a card is an outlined box, a light area is hatched
 * like a section, a rule is a line. Instrument keeps the greys and turns a
 * card (a large light area) into a white panel on its grey ground. */
static bool theme_shade(layer_t *l, int x, int y, int w, int h, int r, uint8_t g)
{
    if (g == G_BLACK || g == G_WHITE) return false;
    if (s7_shade(l, x, y, w, h, g)) return true;
    if (blue()) {
        if (w <= 8 || h <= 8 || g < 8) fill_raw(l, x, y, w, h, G_BLACK);
        else if (w > 60 && h > 60) { fill_raw(l, x, y, w, h, G_WHITE); op_frame(l, x, y, w, h, 3, G_BLACK); }
        else { op_pat(l, x, y, w, h, PAT_HATCH, G_BLACK); op_frame(l, x, y, w, h, 2, G_BLACK); }
        return true;
    }
    if (inst() && g >= 9 && w > 200 && h > 100)   /* a tile, not a bar of a chart */ { op_rrect_r(l, x, y, w, h, r > 0 ? r : 24, G_WHITE); return true; }
    return false;
}

void op_fill(layer_t *l, int x, int y, int w, int h, uint8_t g)
{ if (!theme_shade(l, x, y, w, h, 0, g)) fill_raw(l, x, y, w, h, g); }

void op_pat(layer_t *l, int x, int y, int w, int h, int pat, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_PAT; o->x = x; o->y = y; o->w = w; o->h = h; o->border = (uint8_t)pat; o->g = g; }

void op_frame(layer_t *l, int x, int y, int w, int h, int b, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_FRAME; o->x = x; o->y = y; o->w = w; o->h = h; o->border = b; o->g = flat() ? ink(g) : g; }

void op_text(layer_t *l, int x, int y, const bfont_t *f, uint8_t g, const char *t)
{ if (flat()) g = two(g);
  op_t *o = op_new(l); o->kind = OP_TEXT; o->x = x; o->y = y; o->font = f; o->g = g;
  o->w = draw_font_w(f, t); o->h = f->line_h; snprintf(o->text, sizeof o->text, "%s", t); }

void op_text_c(layer_t *l, int cx, int y, const bfont_t *f, uint8_t g, const char *t)
{ op_text(l, cx - draw_font_w(f, t) / 2, y, f, g, t); }

void op_text_r(layer_t *l, int xr, int y, const bfont_t *f, uint8_t g, const char *t)
{ op_text(l, xr - draw_font_w(f, t), y, f, g, t); }

void op_rrect_r(layer_t *l, int x, int y, int w, int h, int r, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_RRECT; o->x = x; o->y = y; o->w = w; o->h = h; o->border = (uint8_t)r; o->g = g; }
void op_rrect(layer_t *l, int x, int y, int w, int h, int r, uint8_t g)
{ if (theme_shade(l, x, y, w, h, r, g)) return;
  if (flat() || term()) fill_raw(l, x, y, w, h, g); else op_rrect_r(l, x, y, w, h, r, g); }
void op_line(layer_t *l, int x0, int y0, int x1, int y1, int t, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_LINE; o->x = x0; o->y = y0; o->w = x1 - x0; o->h = y1 - y0; o->border = (uint8_t)t; o->g = flat() ? ink(g) : g; }
void op_dash(layer_t *l, int x, int y, int w, int h, int d, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_DASH; o->x = x; o->y = y; o->w = w; o->h = h; o->border = (uint8_t)d; o->g = flat() ? ink(g) : g; }
void op_circle(layer_t *l, int cx, int cy, int r, uint8_t g)
{ op_t *o = op_new(l); o->kind = OP_CIRCLE; o->x = cx; o->y = cy; o->w = r; o->g = flat() ? two(g) : g; }

void op_ring(layer_t *l, int cx, int cy, int r, int b, uint8_t g, uint8_t inner)
{ op_t *o = op_new(l); o->kind = OP_RING; o->x = cx; o->y = cy; o->w = r; o->border = b; o->g = flat() ? two(g) : g; o->h = flat() ? two(inner) : inner; }

static int isqrt_i(int v) { int r = 0; while ((r + 1) * (r + 1) <= v) r++; return r; }

static void layer_row(const layer_t *l, int y, uint8_t *line, uint8_t row[IT8951_ROW_BYTES])
{
    if (!l->on || y < l->y || y >= l->y + l->h) return;
    /* Only the columns being streamed: a 59 px gutter beside the menu used to
     * cost a full-width render of every row. Ops entirely outside are skipped. */
    int wx0, wx1; it8951_stream_window(&wx0, &wx1);
    if (wx0 < l->x) wx0 = l->x;
    if (wx1 > l->x + l->w) wx1 = l->x + l->w;
    if (wx1 <= wx0) return;
    if (l->clear) {                                      /* what the row already holds (the dashboard), so only the ops cover it */
        for (int x = wx0; x < wx1; x++) {
            uint8_t g = (x & 1) ? (uint8_t)(row[x >> 1] & 0x0F) : (uint8_t)(row[x >> 1] >> 4);
            line[x] = l->inv ? (uint8_t)(15 - g) : g;    /* turned back as the row leaves */
        }
    } else memset(line + wx0, l->bg, (size_t)(wx1 - wx0));
    for (int i = 0; i < l->n; i++) {
        const op_t *o = &l->ops[i];
        if (o->kind == OP_FILL || o->kind == OP_FRAME || o->kind == OP_TEXT || o->kind == OP_RRECT || o->kind == OP_DASH || o->kind == OP_PAT) {
            if (o->x >= wx1 || o->x + o->w <= wx0) continue;
        }
        switch (o->kind) {
        case OP_FILL:
            if (y >= o->y && y < o->y + o->h) memset(line + o->x, o->g, (size_t)o->w);
            break;
        case OP_FRAME:
            if (y < o->y || y >= o->y + o->h) break;
            if (y < o->y + o->border || y >= o->y + o->h - o->border) memset(line + o->x, o->g, (size_t)o->w);
            else { memset(line + o->x, o->g, (size_t)o->border); memset(line + o->x + o->w - o->border, o->g, (size_t)o->border); }
            break;
        case OP_TEXT:
            if (y >= o->y && y < o->y + o->h) draw_font_row(o->font, line, W, o->x, o->text, y - o->y, o->g);
            break;
        case OP_CIRCLE: {
            int dy = y - o->y;
            if (dy < -o->w || dy > o->w) break;
            int half = isqrt_i(o->w * o->w - dy * dy);
            int x0 = o->x - half; if (x0 < 0) x0 = 0;
            int x1 = o->x + half; if (x1 >= W) x1 = W - 1;
            memset(line + x0, o->g, (size_t)(x1 - x0 + 1));
            break; }
        case OP_RRECT: {
            if (y < o->y || y >= o->y + o->h) break;
            int r = o->border, d = y - o->y, d2 = o->y + o->h - 1 - y;
            if (d2 < d) d = d2;
            int in = 0;
            if (d < r) { int k = r - d; in = r - isqrt_i(r * r - k * k); }
            if (o->w - 2 * in > 0) memset(line + o->x + in, o->g, (size_t)(o->w - 2 * in));
            break; }
        case OP_LINE: {
            int t = o->border, x0 = o->x, y0 = o->y, x1 = o->x + o->w, y1 = o->y + o->h;
            int ylo = (y0 < y1 ? y0 : y1) - t / 2, yhi = (y0 > y1 ? y0 : y1) + t / 2;
            if (y < ylo || y > yhi) break;
            int xl = x0 < x1 ? x0 : x1, xr = x0 > x1 ? x0 : x1, a, b;
            if (y1 == y0) { a = xl; b = xr; }
            else {
                a = x0 + (y - t / 2 - y0) * (x1 - x0) / (y1 - y0);
                b = x0 + (y + t / 2 - y0) * (x1 - x0) / (y1 - y0);
                if (a > b) { int s = a; a = b; b = s; }
                if (a < xl) a = xl;
                if (b > xr) b = xr;
                if (a > b) break;
            }
            a -= t / 2; b += t / 2;
            if (a < 0) a = 0;
            if (b >= W) b = W - 1;
            memset(line + a, o->g, (size_t)(b - a + 1));
            break; }
        case OP_DASH:
            if (y < o->y || y >= o->y + o->h) break;
            for (int xx = o->x; xx < o->x + o->w; xx += 2 * o->border) {
                int e = xx + o->border; if (e > o->x + o->w) e = o->x + o->w;
                memset(line + xx, o->g, (size_t)(e - xx));
            }
            break;
        case OP_PAT: {
            /* Dithers sit on the screen's own 3 px grid, so two areas side by
             * side join without a seam; a title bar's lines count from its top. */
            if (y < o->y || y >= o->y + o->h) break;
            int a = o->x > wx0 ? o->x : wx0, b = o->x + o->w < wx1 ? o->x + o->w : wx1, cy = y / U;
            uint8_t on = o->g, off = (uint8_t)(15 - o->g);
            if (o->border == PAT_HATCH) {                     /* lines at 45 degrees, 3 px every 15 */
                if (b > a) memset(line + a, off, (size_t)(b - a));
                for (int xx = a + ((15 - (a + y) % 15) % 15); xx < b; xx += 15) memset(line + xx, on, (size_t)(xx + 3 > b ? b - xx : 3));
                break;
            }
            if (o->border == PAT_GRID) {                      /* a dot every 48 px */
                if (b > a) memset(line + a, off, (size_t)(b - a));
                if (y % 48 < 3) for (int xx = a + ((48 - a % 48) % 48); xx < b; xx += 48) memset(line + xx, on, (size_t)(xx + 3 > b ? b - xx : 3));
                break;
            }
            if (o->border == PAT_STRIPES) { if (b > a) memset(line + a, ((y - o->y) / U) & 1 ? off : on, (size_t)(b - a)); break; }
            for (int cx = a / U; cx * U < b; cx++) {         /* a cell at a time */
                bool k = o->border == PAT_50 ? ((cx + cy) & 1) == 0 : ((cx + 2 * (cy & 1)) & 3) == 0;   /* one cell in two, or one in four */
                int c0 = cx * U < a ? a : cx * U, c1 = (cx + 1) * U > b ? b : (cx + 1) * U;
                memset(line + c0, (k != (o->border == PAT_75)) ? on : off, (size_t)(c1 - c0));
            }
            break; }
        case OP_RING: {
            int dy = y - o->y;
            if (dy < -o->w || dy > o->w) break;
            int half = isqrt_i(o->w * o->w - dy * dy);
            memset(line + o->x - half, o->g, (size_t)(2 * half + 1));
            int ri = o->w - o->border;
            if (dy >= -ri && dy <= ri) {
                int hi = isqrt_i(ri * ri - dy * dy);
                memset(line + o->x - hi, (uint8_t)o->h, (size_t)(2 * hi + 1));
            }
            break; }
        }
    }
    if (l->inv) for (int i = wx0; i < wx1; i++) line[i] = (uint8_t)(15 - line[i]);
    draw_pack(row, wx0, line + wx0, wx1 - wx0);
}

/* An op's footprint on the panel. */
void op_bbox(const op_t *o, int *x, int *y, int *w, int *h)
{
    switch (o->kind) {
    case OP_CIRCLE: case OP_RING: *x = o->x - o->w; *y = o->y - o->w; *w = 2 * o->w + 2; *h = 2 * o->w + 2; break;
    case OP_LINE: { int x0 = o->w < 0 ? o->x + o->w : o->x, y0 = o->h < 0 ? o->y + o->h : o->y;
                    *x = x0 - o->border; *y = y0 - o->border; *w = (o->w < 0 ? -o->w : o->w) + 2 * o->border + 1; *h = (o->h < 0 ? -o->h : o->h) + 2 * o->border + 1; break; }
    default: *x = o->x; *y = o->y; *w = o->w; *h = o->h; break;
    }
}
/* Each core has its own scratch line: core 0 renders the web preview from the
 * live layers while core 1 paints the panel from the snapshot. */
static uint8_t s_line[2][W];

void layer_render(const layer_t *l, int y, uint8_t row[IT8951_ROW_BYTES]) { layer_row(l, y, s_line[get_core_num()], row); }

void local_overlay_row(int y, uint8_t row[IT8951_ROW_BYTES])
{
    uint8_t *line = s_line[get_core_num()];
    layer_row(&L_body, y, line, row);
    layer_row(&L_top, y, line, row);
    layer_row(&L_sb, y, line, row);
    layer_row(&L_ring, y, line, row);      /* the alarm screen and confirmations: over everything */
}

/* The panel paints from a frozen copy of the layers, so core 0 can rebuild
 * them while core 1 is still streaming the previous state. */
layer_t P_top, P_body, P_sb, P_ring;        /* what the painter was last handed: the menus mark what differs from these */

/* Every grey to its opposite (white on black): the dark Live page. */
void layer_invert(layer_t *l)
{
    l->bg = (uint8_t)(15 - l->bg);
    for (int i = 0; i < l->n; i++) {
        op_t *o = &l->ops[i];
        o->g = (uint8_t)(15 - o->g);
        if (o->kind == OP_RING) o->h = (int16_t)(15 - o->h);
    }
}

void layer_copy(layer_t *d, const layer_t *s)
{
    d->n = s->n; d->x = s->x; d->y = s->y; d->w = s->w; d->h = s->h; d->bg = s->bg; d->on = s->on; d->inv = s->inv; d->clear = s->clear;
    memcpy(d->ops, s->ops, sizeof(op_t) * (size_t)s->n);
}

void local_snapshot(void)
{
    layer_copy(&P_top, &L_top); layer_copy(&P_body, &L_body);
    layer_copy(&P_sb, &L_sb);   layer_copy(&P_ring, &L_ring);
}

void local_snapshot_row(int y, uint8_t row[IT8951_ROW_BYTES])
{
    uint8_t *line = s_line[get_core_num()];
    layer_row(&P_body, y, line, row);
    layer_row(&P_top, y, line, row);
    layer_row(&P_sb, y, line, row);
    layer_row(&P_ring, y, line, row);
}
