/*
 * hapi.c: Home Assistant by its API and a long-lived access token. See hapi.h.
 */
#include "hapi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"
#include "config.h"
#include "net.h"
#include "net_rest.h"
#include "live.h"
#include "local.h"
#include "psram_heap.h"

void local_flush(void);                 /* app_internal.h */
static void hapi_refresh(void);

/* ---- settings (flash blob slot 7) ------------------------------------------------ */
#define HP_MAGIC  0x48415031u   /* "HAP1" */
#define HP_LIGHTS 6
#define HP_ENT    56
typedef struct {
    char    url[72];                    /* "http://192.168.1.10:8123", no slash at the end */
    char    token[240];
    char    lights[HP_LIGHTS][HP_ENT];
    char    ac[HP_ENT], weather[HP_ENT], cal[HP_ENT];
    uint8_t ct, fan;
    uint8_t rsv[14];
} hp_cfg_t;
static hp_cfg_t C;

/* ---- state ----------------------------------------------------------------------- */
typedef enum { HP_IDLE, HP_OK, HP_AUTH, HP_DOWN, HP_ERR } hp_state_t;
static hp_state_t s_state;
static char       s_err[72];
static uint32_t   s_next_at;            /* nothing before this (pacing, and backing off after a failure) */
static uint32_t   s_backoff;
static uint32_t   s_states_at;          /* the next states poll */
static uint32_t   s_fc_at;              /* the next forecast */
static int        s_fc_step;            /* 0 hourly, 1 daily */
static bool       s_started;

#define STATES_MS   10000u
#define FORECAST_MS (15u * 60u * 1000u)
#define TIMEOUT_MS  5000u
#define SETTLE_MS   400u                /* a change on the panel is sent once it has stood this long */
#define HOLD_MS     2500u               /* ...and the room's own report is left alone this long after */

/* the room link: 0 lights, 1 A/C */
static bool     s_base;                 /* the panel's values at the start are known (never sent) */
static uint32_t s_sent[2], s_pend[2], s_at[2], s_hold[2];
static bool     s_adopt[2];             /* take the room's state at the next poll, whatever the panel says */
enum { T_LIGHT = 1, T_OTHER = 2, T_AC_MODE = 4, T_AC_TEMP = 8, T_AC_FAN = 16 };
static unsigned s_todo;
static struct { bool on; int bright, mode; } s_wl;          /* lights to send */
static struct { int mode, sp_x2, fan; } s_wa;               /* A/C to send */
static struct { bool known; int mode, sp_x2, fan; } s_ra;   /* the A/C as the room last reported it (mode -1: one the panel has no name for) */

static char    *s_list;                 /* the entity list (PSRAM) */
static char    *s_fc;                   /* a forecast reply (PSRAM) */
#define LIST_CAP (160u * 1024u)
#define FC_CAP   (64u * 1024u)

static const char *const AC_MODE[5] = { "off", "heat", "fan_only", "cool", "dry" };
static const char *const AC_FAN[4]  = { "auto", "low", "medium", "high" };

static uint32_t now_ms(void) { return to_ms_since_boot(get_absolute_time()); }
static bool     due(uint32_t at) { return (int32_t)(now_ms() - at) >= 0; }

bool hapi_on(void) { return C.url[0] && C.token[0]; }

static void save(void) { config_blob_save(7, HP_MAGIC, &C, sizeof C); }

void hapi_init(void)
{
    if (!config_blob_load(7, HP_MAGIC, &C, sizeof C)) memset(&C, 0, sizeof C);
    C.url[sizeof C.url - 1] = 0; C.token[sizeof C.token - 1] = 0;
    for (int i = 0; i < HP_LIGHTS; i++) C.lights[i][HP_ENT - 1] = 0;
    C.ac[HP_ENT - 1] = C.weather[HP_ENT - 1] = C.cal[HP_ENT - 1] = 0;
    s_adopt[0] = s_adopt[1] = true;
}

static int n_lights(void) { int n = 0; while (n < HP_LIGHTS && C.lights[n][0]) n++; return n; }

/* ---- requests -------------------------------------------------------------------- */
static char s_url[160];
#define BODY_CAP 2048u
#define TXT_CAP  2048u
static char *s_body;                    /* the request being built, and s_txt a reply being read: PSRAM, the main RAM is nearly full */
static char *s_txt;
static size_t s_bn;

static bool bufs(void)
{
    if (!s_body) s_body = psram_heap_malloc(BODY_CAP);
    if (!s_txt) s_txt = psram_heap_malloc(TXT_CAP);
    return s_body && s_txt;
}

static void b_reset(void) { s_bn = 0; s_body[0] = 0; }
static void b_add(const char *s)
{
    size_t l = strlen(s);
    if (s_bn + l >= BODY_CAP) { s_bn = BODY_CAP; return; }       /* too long: the request is not sent */
    memcpy(s_body + s_bn, s, l + 1); s_bn += l;
}
static bool b_ok(void) { return s_bn < BODY_CAP; }

/* Take a reply: the link's state for the web app, and how long to wait. */
static bool note(rest_status_t st, int http)
{
    uint32_t t = now_ms();
    if (st == REST_OK) {
        if (s_state != HP_OK) printf("hapi: Home Assistant answers\n");
        s_state = HP_OK; s_err[0] = 0; s_backoff = 0; s_next_at = t + 150;
        return true;
    }
    hp_state_t was = s_state;
    if (st == REST_UNAUTH || st == REST_FORBIDDEN) { s_state = HP_AUTH; snprintf(s_err, sizeof s_err, "Home Assistant refused the token"); s_backoff = 60000; }
    else if (st == REST_NET_ERR) { s_state = HP_DOWN; snprintf(s_err, sizeof s_err, "No answer from %.48s", C.url); s_backoff = s_backoff < 10000 ? 10000 : s_backoff < 60000 ? s_backoff * 2 : 60000; }
    else { s_state = HP_ERR; snprintf(s_err, sizeof s_err, "Home Assistant answered %d", http); s_backoff = 30000; }
    if (was != s_state) printf("hapi: %s\n", s_err);
    s_next_at = t + s_backoff;
    return false;
}

static rest_status_t post(const char *path, uint8_t *sink, size_t cap, size_t *len, const char **body, int *http)
{
    snprintf(s_url, sizeof s_url, "%s%s", C.url, path);
    return rest_call("POST", s_url, C.token, s_body, sink, cap, len, body, http, TIMEOUT_MS);
}

/* ---- states: one template, a line a value ------------------------------------------ */
static bool slot_by_weather(int s) { return C.weather[0] && !live_source(s)[0] && (s == LV_OUT_TEMP || s == LV_OUT_COND || s == LV_OUT_HI || s == LV_OUT_LO || s == LV_RAIN); }
static bool slot_by_cal(int s)     { return C.cal[0] && !live_source(s)[0] && s == LV_EVENT; }
static bool slot_by_state(int s)   { return live_is_entity(live_source(s)); }

static void build_states(void)
{
    char l[420];
    b_reset();
    b_add("{\"template\":\"ok=1\\n");
    for (int s = 0; s < LV_COUNT; s++) {
        if (slot_by_state(s)) {
            const char *e = live_source(s);
            /* a weather entity as the temperature's source means its temperature, not "sunny" */
            if (s == LV_OUT_TEMP && !strncmp(e, "weather.", 8)) snprintf(l, sizeof l, "s%d={{state_attr('%s','temperature')}}\\n", s, e);
            else snprintf(l, sizeof l, "s%d={{states('%s')}}\\n", s, e);
            b_add(l);
        } else if (slot_by_weather(s) && s == LV_OUT_TEMP) {
            snprintf(l, sizeof l, "s%d={{state_attr('%s','temperature')}}\\n", s, C.weather); b_add(l);
        } else if (slot_by_weather(s) && s == LV_OUT_COND) {
            snprintf(l, sizeof l, "s%d={{states('%s')}}\\n", s, C.weather); b_add(l);
        } else if (slot_by_cal(s)) {
            /* the next event when it starts within 36 h: "09:00 Dentist", or its name alone for a whole day */
            snprintf(l, sizeof l, "s%d={%% set t=state_attr('%s','start_time') %%}{%% if t and as_timestamp(t)-as_timestamp(now())<129600 %%}"
                     "{%% if not state_attr('%s','all_day') %%}{{as_timestamp(t)|timestamp_custom('%%H:%%M')}} {%% endif %%}"
                     "{{state_attr('%s','message')}}{%% endif %%}\\n", s, C.cal, C.cal, C.cal);
            b_add(l);
        }
    }
    if (n_lights()) {
        b_add("L={% for e in [");
        for (int i = 0; i < n_lights(); i++) { snprintf(l, sizeof l, "%s'%s'", i ? "," : "", C.lights[i]); b_add(l); }
        b_add("] %}{{states(e)}},{{state_attr(e,'brightness')}};{% endfor %}\\n");
    }
    if (C.ac[0]) {
        snprintf(l, sizeof l, "A={{states('%s')}},{{state_attr('%s','temperature')}},{{state_attr('%s','fan_mode')}},{{state_attr('%s','current_temperature')}}\\n",
                 C.ac, C.ac, C.ac, C.ac);
        b_add(l);
    }
    b_add("\"}");
}

static bool blank(const char *v) { return !v[0] || !strcmp(v, "unknown") || !strcmp(v, "unavailable") || !strcmp(v, "None") || !strcmp(v, "none"); }

static uint32_t sig_l(const local_state_t *L) { return 1u + (L->lights_on ? 1u : 0u) + ((uint32_t)L->bright << 1) + ((uint32_t)L->light_mode << 9); }
static uint32_t sig_a(const local_state_t *L) { return 1u + (uint32_t)L->ac_mode + ((uint32_t)L->sp_x2 << 4) + ((uint32_t)L->fan << 12); }

static void setf(const char *key, const char *fmt, int a, int b)
{
    char v[16]; snprintf(v, sizeof v, fmt, a, b);
    local_set(key, v);
}

/* "on,128;off,None;": the room's lights onto the panel. */
static void room_lights(char *v)
{
    bool any = false, on = false; int top = -1;
    for (char *e = strtok(v, ";"); e; e = strtok(NULL, ";")) {
        char *c = strchr(e, ','); if (c) *c++ = 0;
        if (blank(e)) continue;
        any = true;
        if (!strcmp(e, "on")) {
            on = true;
            if (c && *c >= '0' && *c <= '9') { int p = (atoi(c) * 100 + 127) / 255; if (p > top) top = p; }
        }
    }
    local_state_t *L = local_state();
    if (!any || !due(s_hold[0]) || (!s_adopt[0] && sig_l(L) != s_sent[0])) return;   /* not while a change of the panel's is on its way */
    bool ch = false;
    if (on && top >= 0) {
        if (top < 5) top = 5;
        if (top > 100) top = 100;
        if (abs(top - L->bright) > 3 || (s_adopt[0] && top != L->bright)) { setf("bright", "%d", top, 0); ch = true; }
    }
    if (on != L->lights_on) { setf("lights_on", "%d", on ? 1 : 0, 0); ch = true; }
    s_adopt[0] = false;
    s_sent[0] = s_pend[0] = sig_l(local_state());
    if (ch) { printf("hapi: the room's lights are %s\n", on ? "on" : "off"); local_flush(); }
}

/* "cool,22.5,auto,23.1": the room's A/C onto the panel. */
static void room_ac(char *v)
{
    char *f[4] = { v, NULL, NULL, NULL };
    for (int i = 1; i < 4 && f[i - 1]; i++) { f[i] = strchr(f[i - 1], ','); if (f[i]) *f[i]++ = 0; }
    if (blank(f[0])) return;
    int mode = -1, fan = -1;
    for (int i = 0; i < 5; i++) if (!strcmp(f[0], AC_MODE[i])) mode = i;
    if (f[2]) for (int i = 0; i < 4; i++) if (!strcmp(f[2], AC_FAN[i])) fan = i;
    double sp = f[1] && !blank(f[1]) ? atof(f[1]) : 0;
    int sp_x2 = sp >= 16 && sp <= 30 ? (int)(sp * 2 + 0.5) : 0;
    local_state_t *L = local_state();
    if (f[3] && !blank(f[3])) { double r = atof(f[3]); if (r > -40 && r < 60) L->room_x10 = (int)(r * 10 + (r < 0 ? -0.5 : 0.5)); }
    s_ra.known = true; s_ra.mode = mode; s_ra.sp_x2 = sp_x2; s_ra.fan = fan;
    if (!due(s_hold[1]) || (!s_adopt[1] && sig_a(L) != s_sent[1])) return;
    bool ch = false;
    if (mode >= 0 && mode != L->ac_mode) { setf("ac_mode", "%d", mode, 0); ch = true; }
    if (mode > 0 && mode != 2 && sp_x2 && sp_x2 != L->sp_x2) { setf("setpoint", "%d.%d", sp_x2 / 2, (sp_x2 % 2) * 5); ch = true; }
    if (C.fan && mode > 0 && fan >= 0 && fan != L->fan) { setf("fan", "%d", fan, 0); ch = true; }
    s_adopt[1] = false;
    s_sent[1] = s_pend[1] = sig_a(local_state());
    if (ch) { printf("hapi: the room's A/C is %s\n", f[0]); local_flush(); }
}

static void poll_states(void)
{
    build_states();
    if (!b_ok()) { printf("hapi: too many entities for one request\n"); s_states_at = now_ms() + 60000; return; }
    const char *body = NULL; int http = 0;
    rest_status_t st = post("/api/template", NULL, 0, NULL, &body, &http);
    s_states_at = now_ms() + STATES_MS;
    if (!note(st, http) || !body) return;

    char *txt = s_txt;
    snprintf(txt, TXT_CAP, "%s", body);
    uint32_t seen = 0;
    char *save_p = NULL;
    for (char *ln = strtok_r(txt, "\n", &save_p); ln; ln = strtok_r(NULL, "\n", &save_p)) {
        char *eq = strchr(ln, '=');
        if (!eq) continue;
        *eq++ = 0;
        while (*ln == ' ' || *ln == '\r') ln++;
        size_t k = strlen(eq);
        while (k && (eq[k - 1] == '\r' || eq[k - 1] == ' ')) eq[--k] = 0;
        if (ln[0] == 's' && ln[1] >= '0' && ln[1] <= '9') {
            int s = atoi(ln + 1);
            if (s < 0 || s >= LV_COUNT) continue;
            seen |= 1u << s;
            if (s == LV_OUT_COND) {                  /* a weather entity's "partlycloudy", "clear-night": as words */
                if (!strcmp(eq, "partlycloudy")) eq = "partly cloudy";
                else for (char *q = eq; *q; q++) if (*q == '-') *q = ' ';
            }
            live_put(s, blank(eq) ? NULL : eq);
        } else if (!strcmp(ln, "L")) room_lights(eq);
        else if (!strcmp(ln, "A")) room_ac(eq);
    }
    /* a line that ended up empty is trimmed away by Home Assistant: that slot has no value */
    for (int s = 0; s < LV_COUNT; s++)
        if (!(seen & (1u << s)) && (slot_by_state(s) || slot_by_cal(s) || (slot_by_weather(s) && (s == LV_OUT_TEMP || s == LV_OUT_COND)))) live_put(s, NULL);
}

/* ---- the forecast: today's high and low, and the chance of rain by the hour ---------- */
static bool num_after(const char *obj, const char *end, const char *key, double *out)
{
    size_t kl = strlen(key);
    for (const char *p = obj; p + kl < end; p++) {
        if (*p != '"' || strncmp(p + 1, key, kl) || p[kl + 1] != '"') continue;
        const char *q = p + kl + 2;
        while (q < end && (*q == ' ' || *q == ':')) q++;
        char *e; double v = strtod(q, &e);
        if (e == q) return false;                     /* null */
        *out = v; return true;
    }
    return false;
}

static void poll_forecast(void)
{
    bool hourly = s_fc_step == 0;
    if (!s_fc) s_fc = psram_heap_malloc(FC_CAP);
    if (!s_fc) { s_fc_at = now_ms() + FORECAST_MS; return; }
    b_reset();
    char l[160]; snprintf(l, sizeof l, "{\"entity_id\":\"%s\",\"type\":\"%s\"}", C.weather, hourly ? "hourly" : "daily"); b_add(l);
    size_t len = 0; int http = 0;
    rest_status_t st = post("/api/services/weather/get_forecasts?return_response", (uint8_t *)s_fc, FC_CAP - 1, &len, NULL, &http);
    if (hourly) s_fc_step = 1; else { s_fc_step = 0; s_fc_at = now_ms() + FORECAST_MS; }
    if (st != REST_OK) {
        /* no forecast of this kind is the weather entity's business, not the link's */
        if (st == REST_HTTP_ERR && (http == 400 || http == 500)) { printf("hapi: %s has no %s forecast (%d)\n", C.weather, hourly ? "hourly" : "daily", http); s_next_at = now_ms() + 150; }
        else note(st, http);
        return;
    }
    note(st, http);
    s_fc[len] = 0;
    const char *p = strstr(s_fc, "\"forecast\"");
    p = p ? strchr(p, '[') : NULL;
    if (!p) return;
    if (hourly) {
        char out[48]; size_t n = 0; int k = 0;
        while (k < 8) {
            const char *a = strchr(p, '{'), *b = a ? strchr(a, '}') : NULL;
            double v;
            if (!b || !num_after(a, b, "precipitation_probability", &v)) break;
            n += (size_t)snprintf(out + n, sizeof out - n, "%s%d", k ? "," : "", (int)(v + 0.5));
            k++; p = b + 1;
        }
        if (slot_by_weather(LV_RAIN)) live_put(LV_RAIN, k ? out : NULL);
    } else {
        const char *a = strchr(p, '{'), *b = a ? strchr(a, '}') : NULL;
        double hi, lo; char v[16];
        if (b && slot_by_weather(LV_OUT_HI)) { if (num_after(a, b, "temperature", &hi)) { live_fmt_dec(v, sizeof v, hi, 0); live_put(LV_OUT_HI, v); } else live_put(LV_OUT_HI, NULL); }
        if (b && slot_by_weather(LV_OUT_LO)) { if (num_after(a, b, "templow", &lo)) { live_fmt_dec(v, sizeof v, lo, 0); live_put(LV_OUT_LO, v); } else live_put(LV_OUT_LO, NULL); }
    }
}

/* ---- the room: the panel's Lights and A/C to Home Assistant ------------------------- */
static void b_entities(bool lights)
{
    b_add("{\"entity_id\":[");
    bool first = true;
    for (int i = 0; i < n_lights(); i++) {
        if ((strncmp(C.lights[i], "light.", 6) == 0) != lights) continue;
        if (!first) b_add(",");
        b_add("\""); b_add(C.lights[i]); b_add("\""); first = false;
    }
    b_add("]");
}

static void send_one(void)
{
    char l[160]; const char *path = NULL; int http = 0;
    b_reset();
    if (s_todo & T_LIGHT) {
        s_todo &= ~T_LIGHT;
        b_entities(true);
        if (s_wl.on) {
            snprintf(l, sizeof l, ",\"brightness_pct\":%d", s_wl.bright); b_add(l);
            if (C.ct) { snprintf(l, sizeof l, ",\"color_temp_kelvin\":%d", s_wl.mode ? 2200 : 2700); b_add(l); }
        }
        b_add("}");
        path = s_wl.on ? "/api/services/light/turn_on" : "/api/services/light/turn_off";
    } else if (s_todo & T_OTHER) {
        s_todo &= ~T_OTHER;
        b_entities(false); b_add("}");
        path = s_wl.on ? "/api/services/homeassistant/turn_on" : "/api/services/homeassistant/turn_off";
    } else if (s_todo & T_AC_MODE) {
        s_todo &= ~T_AC_MODE;
        snprintf(l, sizeof l, "{\"entity_id\":\"%s\",\"hvac_mode\":\"%s\"}", C.ac, AC_MODE[s_wa.mode]); b_add(l);
        path = "/api/services/climate/set_hvac_mode";
    } else if (s_todo & T_AC_TEMP) {
        s_todo &= ~T_AC_TEMP;
        snprintf(l, sizeof l, "{\"entity_id\":\"%s\",\"temperature\":%d.%d}", C.ac, s_wa.sp_x2 / 2, (s_wa.sp_x2 % 2) * 5); b_add(l);
        path = "/api/services/climate/set_temperature";
    } else if (s_todo & T_AC_FAN) {
        s_todo &= ~T_AC_FAN;
        snprintf(l, sizeof l, "{\"entity_id\":\"%s\",\"fan_mode\":\"%s\"}", C.ac, AC_FAN[s_wa.fan]); b_add(l);
        path = "/api/services/climate/set_fan_mode";
    }
    if (!path || !b_ok()) return;
    static uint8_t drop[256];                        /* the reply lists every state that changed: not wanted */
    rest_status_t st = post(path, drop, sizeof drop, NULL, NULL, &http);
    printf("hapi: %s %s -> %d\n", path + 14, s_body, http);
    if (st == REST_HTTP_ERR && http == 400) { s_next_at = now_ms() + 150; return; }   /* the entity can't do that: not the link's fault */
    note(st, http);
}

/* Notice a change on the panel and queue it for the room. */
static void room_track(void)
{
    const local_state_t *L = local_state();
    uint32_t t = now_ms(), now[2] = { sig_l(L), sig_a(L) };
    if (!s_base) { for (int i = 0; i < 2; i++) s_sent[i] = s_pend[i] = now[i]; s_base = true; }
    for (int i = 0; i < 2; i++) {
        if (now[i] != s_pend[i]) { s_pend[i] = now[i]; s_at[i] = t; }
        if (now[i] == s_sent[i] || t - s_at[i] < SETTLE_MS) continue;
        s_sent[i] = now[i];
        if (s_adopt[i]) continue;                    /* the room's state has not been read yet: nothing is sent blind */
        if (i == 0 && n_lights()) {
            bool lights = false, other = false;
            for (int k = 0; k < n_lights(); k++) { if (!strncmp(C.lights[k], "light.", 6)) lights = true; else other = true; }
            s_wl.on = L->lights_on; s_wl.bright = L->bright; s_wl.mode = L->light_mode;
            s_todo = (s_todo & ~(unsigned)(T_LIGHT | T_OTHER)) | (lights ? T_LIGHT : 0) | (other ? T_OTHER : 0);
        } else if (i == 1 && C.ac[0]) {
            int m = L->ac_mode;
            bool was_off = !s_ra.known || s_ra.mode <= 0;
            s_wa.mode = m; s_wa.sp_x2 = L->sp_x2; s_wa.fan = L->fan;
            s_todo &= ~(unsigned)(T_AC_MODE | T_AC_TEMP | T_AC_FAN);
            if (!s_ra.known || s_ra.mode != m) s_todo |= T_AC_MODE;
            if ((m == 1 || m == 3) && (was_off || s_ra.sp_x2 != L->sp_x2)) s_todo |= T_AC_TEMP;
            if (C.fan && m > 0 && (was_off || s_ra.fan != L->fan)) s_todo |= T_AC_FAN;
        } else continue;
        s_hold[i] = t + HOLD_MS;
        s_states_at = t + HOLD_MS + 500;             /* then see what the room made of it */
    }
}

void hapi_poll(void)
{
    if (!hapi_on() || !bufs()) return;
    room_track();
    if (!net_connected() || rest_busy() || !due(s_next_at)) return;
    if (!s_started) { s_started = true; s_states_at = now_ms(); s_fc_at = now_ms() + 2000; }
    if (s_todo && s_state != HP_AUTH) { send_one(); return; }
    if (due(s_states_at)) { poll_states(); return; }
    if (C.weather[0] && s_state == HP_OK && due(s_fc_at) &&
        (slot_by_weather(LV_RAIN) || slot_by_weather(LV_OUT_HI) || slot_by_weather(LV_OUT_LO))) { poll_forecast(); return; }
}

/* ---- the entity picker ---------------------------------------------------------------- */
int hapi_entities(const char *domains, const char **out, size_t *len)
{
    static const char NOT_SET[] = "Home Assistant's address and token are not set";
    static const char BUSY[] = "busy";
    *out = NOT_SET; *len = sizeof NOT_SET - 1;
    if (!hapi_on()) return 400;
    *out = BUSY; *len = sizeof BUSY - 1;
    if (rest_busy() || !net_connected()) return 503;
    if (!s_list) s_list = psram_heap_malloc(LIST_CAP);
    if (!s_list || !bufs()) return 503;

    char l[96];
    b_reset();
    b_add("{\"template\":\"{% for s in states");
    if (domains && domains[0]) {
        b_add("|selectattr('domain','in',[");
        const char *p = domains; bool first = true;
        while (*p) {
            size_t k = strcspn(p, ",");
            bool ok = k > 0 && k < 40;
            for (size_t i = 0; ok && i < k; i++) ok = (p[i] >= 'a' && p[i] <= 'z') || p[i] == '_';
            if (ok) { snprintf(l, sizeof l, "%s'%.*s'", first ? "" : ",", (int)k, p); b_add(l); first = false; }
            p += k; if (*p == ',') p++;
        }
        b_add("])");
    }
    b_add(" %}{{s.entity_id}}\\t{{s.name}}\\t{{s.state}}\\t{{s.attributes.unit_of_measurement|default('')}}\\n{% endfor %}\"}");
    size_t n = 0; int http = 0;
    rest_status_t st = post("/api/template", (uint8_t *)s_list, LIST_CAP - 1, &n, NULL, &http);
    note(st, http);
    if (st != REST_OK) {
        *out = s_err; *len = strlen(s_err);
        return st == REST_UNAUTH || st == REST_FORBIDDEN ? 401 : 502;
    }
    if (n >= LIST_CAP - 1) { while (n && s_list[n - 1] != '\n') n--; }     /* cut at a whole line */
    *out = s_list; *len = n;
    return 200;
}

/* ---- settings --------------------------------------------------------------------------- */
static bool ent_ok(const char *e) { return !e[0] || (live_is_entity(e) && strlen(e) < HP_ENT); }

bool hapi_configure(const char *v)
{
    const char *bar = strchr(v, '|');
    if (!bar) return false;
    char f[12]; snprintf(f, sizeof f, "%.*s", (int)(bar - v < 11 ? bar - v : 11), v);
    const char *a = bar + 1;
    while (*a == ' ') a++;
    if (!strcmp(f, "url")) {
        char u[sizeof C.url];
        if (a[0] && strncmp(a, "http://", 7) && strncmp(a, "https://", 8)) snprintf(u, sizeof u, "http://%.60s", a);
        else snprintf(u, sizeof u, "%s", a);
        size_t k = strlen(u);
        while (k && (u[k - 1] == '/' || u[k - 1] == ' ')) u[--k] = 0;
        snprintf(C.url, sizeof C.url, "%s", u);
    } else if (!strcmp(f, "token")) {
        if (strlen(a) >= sizeof C.token) return false;
        for (const char *p = a; *p; p++) if (*p <= ' ' || *p == '"' || *p == '\\' || *p > '~') return false;
        snprintf(C.token, sizeof C.token, "%s", a);
    } else if (!strcmp(f, "lights")) {
        char list[HP_LIGHTS][HP_ENT]; int n = 0;
        memset(list, 0, sizeof list);
        while (*a) {
            size_t k = strcspn(a, ",");
            char e[HP_ENT + 8]; snprintf(e, sizeof e, "%.*s", (int)(k < sizeof e - 1 ? k : sizeof e - 1), a);
            if (e[0]) { if (!ent_ok(e) || n >= HP_LIGHTS) return false; snprintf(list[n++], HP_ENT, "%.55s", e); }
            a += k; if (*a == ',') a++;
        }
        memcpy(C.lights, list, sizeof C.lights);
        s_adopt[0] = true; s_todo &= ~(unsigned)(T_LIGHT | T_OTHER);
    } else if (!strcmp(f, "ac"))      { if (!ent_ok(a)) return false; snprintf(C.ac, HP_ENT, "%s", a); s_adopt[1] = true; s_ra.known = false; s_todo &= ~(unsigned)(T_AC_MODE | T_AC_TEMP | T_AC_FAN); }
    else if (!strcmp(f, "weather"))   { if (!ent_ok(a)) return false; snprintf(C.weather, HP_ENT, "%s", a); live_put(LV_OUT_HI, NULL); live_put(LV_OUT_LO, NULL); live_put(LV_RAIN, NULL); }
    else if (!strcmp(f, "cal"))       { if (!ent_ok(a)) return false; snprintf(C.cal, HP_ENT, "%s", a); }
    else if (!strcmp(f, "ct"))        C.ct = atoi(a) != 0;
    else if (!strcmp(f, "fan"))       C.fan = atoi(a) != 0;
    else return false;
    save();
    printf("hapi: %s saved\n", f);
    hapi_refresh();
    return true;
}

static void hapi_refresh(void)
{
    s_state = HP_IDLE; s_err[0] = 0; s_backoff = 0;
    s_next_at = s_states_at = now_ms(); s_fc_at = now_ms() + 1500; s_fc_step = 0;
}

size_t hapi_json(char *b, size_t cap)
{
    static const char *const ST[] = { "checking", "connected", "token refused", "no answer", "error" };
    size_t n = 0;
#define J(...) do { int k = snprintf(b + n, cap > n ? cap - n : 0, __VA_ARGS__); if (k > 0) n += (size_t)k; } while (0)
    J("{\"url\":\"%s\",\"has_token\":%d,\"state\":\"%s\",\"error\":\"%s\",\"lights\":[", C.url, C.token[0] ? 1 : 0,
      !C.url[0] ? "no address set" : !C.token[0] ? "no token set" : ST[s_state], s_err);
    for (int i = 0; i < n_lights(); i++) J("%s\"%s\"", i ? "," : "", C.lights[i]);
    J("],\"ac\":\"%s\",\"weather\":\"%s\",\"cal\":\"%s\",\"ct\":%d,\"fan\":%d}", C.ac, C.weather, C.cal, C.ct, C.fan);
#undef J
    return n < cap ? n : cap - 1;
}
