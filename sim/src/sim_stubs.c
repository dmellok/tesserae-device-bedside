/*
 * sim_stubs.c: the parts of the board with nothing to simulate yet:
 *   power.h   the PowerBoost battery monitor: always on mains, 100 %
 *   psram.h   the 8 MB PSRAM: an array (see sim/override/psram.h)
 */
#include "sim.h"
#include "sim_sdk.h"
#include "power.h"
#include "psram.h"

/* ---- power ---- */
void  power_init(void) {}
bool  power_tick(void) { return false; }
bool  power_detect(void) { return false; }
bool  power_on_battery(void) { return false; }
bool  power_low(void) { return false; }
int   power_percent(void) { return 100; }
/* The readings wander as the device's do: nothing may take a new reading for a change of state
 * (0.15.1 sent the whole state to the MQTT broker four times a second because of them). */
static int jitter(void) { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (int)(x % 7u) - 3; }
float power_battery_v(void) { return 4.15f + (float)jitter() * 0.001f; }
float power_usb_v(void) { return 5.05f + (float)jitter() * 0.001f; }
int   power_adc_pin_mv(int ch) { return 1200 + 100 * ch + jitter(); }

/* ---- the watchdog (crash.c): nothing here hangs ---- */
void wd_start(void) {}
void wd_beat(void) {}
void wd_stop(void) {}
bool wd_fired(void) { return false; }

/* ---- PSRAM ---- */
uint8_t sim_psram[SIM_PSRAM_BYTES] __attribute__((aligned(16)));
size_t psram_init(uint cs) { (void)cs; return SIM_PSRAM_BYTES; }
bool psram_test(size_t n) { (void)n; return true; }
