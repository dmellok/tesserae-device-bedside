/*
 * live.c: live dashboard values from Home Assistant over MQTT. See live.h.
 */
#include "live.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "config.h"

static const char *const KEYS[LV_COUNT] = {
    "outside_temp", "outside_cond", "outside_high", "outside_low", "rain_hourly",
    "bedroom_temp", "bedroom_humidity", "washer",
    "front_door", "back_door", "garage",
    "bins", "bins_when", "next_event",
};
static const char *const NAMES[LV_COUNT] = {
    "Outside temperature", "Outside conditions", "Today's high", "Today's low", "Chance of rain, hourly",
    "Bedroom temperature", "Bedroom humidity", "Washing machine",
    "Front door", "Back door", "Garage",
    "Bins", "Bins: when", "Next calendar event",
};
const char *live_key(int s)  { return (s >= 0 && s < LV_COUNT) ? KEYS[s] : ""; }
const char *live_name(int s) { return (s >= 0 && s < LV_COUNT) ? NAMES[s] : ""; }

/* ---- settings (flash blob slot 3) ---- */
#define LV_MAGIC 0x4C495631u   /* "LIV1" */
typedef struct {
    char  ss_base[32];
    char  src[LV_COUNT][56];
    float lat, lon;
} lv_cfg_t;
static lv_cfg_t C;
static uint32_t s_gen = 1;

static void save(void) { config_blob_save(3, LV_MAGIC, &C, sizeof C); s_gen++; }

static void labels_load(void);
void live_init(void)
{
    if (!config_blob_load(3, LV_MAGIC, &C, sizeof C)) {
        memset(&C, 0, sizeof C);
        snprintf(C.ss_base, sizeof C.ss_base, "homeassistant_states");
        C.lat = -37.80f; C.lon = 144.97f;            /* Melbourne, as the dashboards' weather */
    }
    C.ss_base[sizeof C.ss_base - 1] = 0;
    for (int i = 0; i < LV_COUNT; i++) C.src[i][sizeof C.src[i] - 1] = 0;
    labels_load();
}

/* ---- names (flash blob slot 8) ---- */
#define LB_MAGIC 0x4C424C31u   /* "LBL1" */
static struct { char name[LV_COUNT][20]; uint8_t kind[LV_COUNT]; char title[3][16]; } B;
static const char *const LABELS[LV_COUNT] = {
    "Outside", "Conditions", "High", "Low", "Chance of rain",
    "Temperature", "Humidity", "Washing",
    "Front door", "Back door", "Garage",
    "Bins", "When", "Next event",
};
static const char *const TITLES[3] = { "Bedroom", "Home", "Reminders" };

static void labels_load(void)
{
    if (!config_blob_load(8, LB_MAGIC, &B, sizeof B)) memset(&B, 0, sizeof B);
    for (int i = 0; i < LV_COUNT; i++) { B.name[i][sizeof B.name[i] - 1] = 0; if (B.kind[i] > LVK_SHOW) B.kind[i] = 0; }
    for (int i = 0; i < 3; i++) B.title[i][sizeof B.title[i] - 1] = 0;
}
static void label_put(char *dst, size_t cap, const char *t)
{
    size_t k = 0;
    while (*t == ' ') t++;
    for (; *t && k + 1 < cap; t++) if (*t >= ' ' && *t <= '~' && *t != '"' && *t != '\\' && *t != '<') dst[k++] = *t;   /* the panel's fonts, and safe in the state JSON */
    while (k && dst[k - 1] == ' ') k--;
    dst[k] = 0;
    config_blob_save(8, LB_MAGIC, &B, sizeof B); s_gen++;
}
const char *live_label(int s) { return (s < 0 || s >= LV_COUNT) ? "" : B.name[s][0] ? B.name[s] : LABELS[s]; }
const char *live_title(int i) { return (i < 0 || i > 2) ? "" : B.title[i][0] ? B.title[i] : TITLES[i]; }
int  live_kind(int s) { return (s >= 0 && s < LV_COUNT) ? B.kind[s] : 0; }
void live_set_label(int s, const char *t) { if (s >= 0 && s < LV_COUNT) label_put(B.name[s], sizeof B.name[s], t); }
void live_set_title(int i, const char *t) { if (i >= 0 && i < 3) label_put(B.title[i], sizeof B.title[i], t); }
void live_set_kind(int s, int k) { if (s >= 0 && s < LV_COUNT && k >= 0 && k <= LVK_SHOW) { B.kind[s] = (uint8_t)k; config_blob_save(8, LB_MAGIC, &B, sizeof B); s_gen++; } }

const char *live_source(int s) { return (s >= 0 && s < LV_COUNT) ? C.src[s] : ""; }
const char *live_ss_base(void) { return C.ss_base; }
void live_location(float *lat, float *lon) { *lat = C.lat; *lon = C.lon; }
uint32_t live_sources_gen(void) { return s_gen; }

void live_topic(int s, const char *base, char *out, size_t n)
{
    const char *src = live_source(s);
    if (!src[0]) { snprintf(out, n, "%s/live/%s", base, KEYS[s]); return; }
    if (strchr(src, '/')) { snprintf(out, n, "%s", src); return; }
    const char *dot = strchr(src, '.');                 /* entity id -> Statestream topic */
    if (dot) snprintf(out, n, "%s/%.*s/%s/state", C.ss_base, (int)(dot - src), src, dot + 1);
    else snprintf(out, n, "%s/live/%s", base, KEYS[s]);
}

void live_put(int s, const char *v);
bool live_set_source(int s, const char *src)
{
    if (s < 0 || s >= LV_COUNT) return false;
    while (*src == ' ') src++;
    snprintf(C.src[s], sizeof C.src[s], "%s", src);
    live_put(s, NULL);                            /* the old source's value is not this one's */
    save();
    return true;
}
void live_set_ss_base(const char *b) { snprintf(C.ss_base, sizeof C.ss_base, "%s", b[0] ? b : "homeassistant_states"); save(); }
void live_set_location(float lat, float lon) { C.lat = lat; C.lon = lon; save(); }

/* ---- values ---- */
typedef struct { char v[48]; bool known; uint32_t changed_ms; } val_t;
static val_t V[LV_COUNT];
static char           s_pend[LV_COUNT][48];
static volatile uint32_t s_pend_mask;
static uint32_t s_put_mask;                       /* slots live_put() changed since the last live_service() */

#define HIST 25                                   /* 12 h at 30 min */
static float    s_hist[HIST];
static int      s_hn;
static uint32_t s_hist_ms;

bool live_on_message(const char *topic, const char *payload, const char *base)
{
    char t[112];
    bool hit = false;
    for (int s = 0; s < LV_COUNT; s++) {
        live_topic(s, base, t, sizeof t);
        if (strcmp(t, topic)) continue;
        snprintf(s_pend[s], sizeof s_pend[s], "%s", payload);
        s_pend_mask |= 1u << s;
        hit = true;
    }
    return hit;
}

uint32_t live_service(void)
{
    uint32_t changed = s_put_mask, now = to_ms_since_boot(get_absolute_time());
    s_put_mask = 0;
    if (s_pend_mask) {
        uint32_t ints = save_and_disable_interrupts();   /* the lwIP IRQ writes these */
        uint32_t m = s_pend_mask; s_pend_mask = 0;
        char tmp[LV_COUNT][48];
        for (int s = 0; s < LV_COUNT; s++) if (m & (1u << s)) memcpy(tmp[s], s_pend[s], sizeof tmp[s]);
        restore_interrupts(ints);
        for (int s = 0; s < LV_COUNT; s++) {
            if (!(m & (1u << s))) continue;
            if (V[s].known && !strcmp(V[s].v, tmp[s])) continue;
            memcpy(V[s].v, tmp[s], sizeof V[s].v);
            V[s].known = true; V[s].changed_ms = now;
            changed |= 1u << s;
        }
    }
    /* bedroom history: a sample every 30 min (and the first one straight away) */
    if (V[LV_BED_TEMP].known && (!s_hn || now - s_hist_ms >= 30u * 60u * 1000u)) {
        float t = (float)atof(V[LV_BED_TEMP].v);
        if (s_hn == HIST) { memmove(s_hist, s_hist + 1, sizeof s_hist[0] * (HIST - 1)); s_hn--; }
        s_hist[s_hn++] = t; s_hist_ms = now;
        changed |= 1u << LV_BED_TEMP;
    }
    return changed;
}

bool live_is_entity(const char *src)
{
    const char *dot = strchr(src, '.');
    if (!dot || dot == src || !dot[1] || strchr(src, '/')) return false;
    for (const char *p = src; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || (p == dot))) return false;
    return true;
}

void live_put(int s, const char *v)
{
    if (s < 0 || s >= LV_COUNT) return;
    if (!v || !v[0]) {
        if (V[s].known) { V[s].known = false; V[s].v[0] = 0; s_put_mask |= 1u << s; }
        return;
    }
    char t[sizeof V[s].v]; snprintf(t, sizeof t, "%s", v);
    if (V[s].known && !strcmp(V[s].v, t)) return;
    memcpy(V[s].v, t, sizeof t);
    V[s].known = true; V[s].changed_ms = to_ms_since_boot(get_absolute_time());
    s_put_mask |= 1u << s;
}

const char *live_value(int s) { return (s >= 0 && s < LV_COUNT && V[s].known) ? V[s].v : ""; }
bool live_known(int s) { return s >= 0 && s < LV_COUNT && V[s].known; }
uint32_t live_age_s(int s) { return (s >= 0 && s < LV_COUNT && V[s].known) ? (to_ms_since_boot(get_absolute_time()) - V[s].changed_ms) / 1000u : 0; }
int live_history(float *out, int max) { int n = s_hn < max ? s_hn : max; memcpy(out, s_hist + (s_hn - n), sizeof(float) * (size_t)n); return n; }

/* ---- sunrise (NOAA's simplified equations) ---- */
int live_sunrise_min(int y, int m, int d, int32_t tz_s)
{
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int doy = cum[(m - 1) % 12] + d + ((m > 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0)) ? 1 : 0);
    const float pi = 3.14159265f, rad = pi / 180.0f;
    float g = 2.0f * pi / 365.0f * ((float)doy - 1.0f);
    float eqt = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g) - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));
    float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g) - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g)
               - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);
    float lat = C.lat * rad;
    float c = cosf(90.833f * rad) / (cosf(lat) * cosf(decl)) - tanf(lat) * tanf(decl);
    if (c < -1.0f || c > 1.0f) return -1;
    float ha = acosf(c) / rad;
    float utc_min = 720.0f - 4.0f * (C.lon + ha) - eqt;
    int local = (int)lroundf(utc_min + (float)tz_s / 60.0f);
    return ((local % 1440) + 1440) % 1440;
}

void live_fmt_dec(char *b, size_t n, double v, int dec)
{
    long scale = 1; for (int i = 0; i < dec; i++) scale *= 10;
    long q = lround(v * (double)scale);
    const char *sign = q < 0 ? "-" : "";
    if (q < 0) q = -q;
    if (dec) snprintf(b, n, "%s%ld.%0*ld", sign, q / scale, dec, q % scale);
    else snprintf(b, n, "%s%ld", sign, q);
}

size_t live_json(char *b, size_t cap)
{
    size_t n = 0;
#define J(...) do { int k = snprintf(b + n, cap > n ? cap - n : 0, __VA_ARGS__); if (k > 0) n += (size_t)k; } while (0)
    char la[16], lo[16]; live_fmt_dec(la, sizeof la, C.lat, 4); live_fmt_dec(lo, sizeof lo, C.lon, 4);
    J("{\"ss_base\":\"%s\",\"lat\":%s,\"lon\":%s,\"titles\":[\"%s\",\"%s\",\"%s\"],\"slots\":[", C.ss_base, la, lo, live_title(0), live_title(1), live_title(2));
    for (int s = 0; s < LV_COUNT; s++) {
        char v[100]; size_t k = 0;
        for (const char *p = live_value(s); *p && k + 2 < sizeof v; p++) { if (*p == '"' || *p == '\\') v[k++] = '\\'; v[k++] = (unsigned char)*p < 0x20 ? ' ' : *p; }
        v[k] = 0;
        J("%s{\"key\":\"%s\",\"name\":\"%s\",\"label\":\"%s\",\"kind\":%d,\"src\":\"%s\",\"value\":\"%s\",\"known\":%d,\"age_s\":%lu}", s ? "," : "",
          KEYS[s], NAMES[s], live_label(s), live_kind(s), C.src[s], v, live_known(s), (unsigned long)live_age_s(s));
    }
    J("]}");
#undef J
    return n < cap ? n : cap - 1;
}
