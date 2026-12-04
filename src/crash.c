/*
 * crash.c: a system error restarts the panel, and leaves word of what it was
 *
 * A hard fault (a bad pointer, an undefined instruction, a fault that could
 * not be handled) or an SDK panic() used to stop the panel where it stood,
 * with the last frame on the glass and a clock that no longer ran. Now it
 * writes what happened into the watchdog's scratch registers, which survive
 * the restart, and restarts; main.c reads them at boot and the UI says so
 * (the System 7 theme with its bomb, local_system_error()).
 *
 * A fault that comes back within a minute of every start would restart for
 * ever, the glass flashing each time: after CRASH_EARLY_MAX of those in a row
 * the panel stops where it is, as it used to. main.c clears the count once a
 * start has run for a minute.
 *
 * A hang is the other way to stop: nothing faults, the main loop just never
 * comes round again (a wait with no way out, a loop that cannot end), and the
 * glass keeps its last frame for good. The watchdog further down restarts the
 * panel from that too.
 *
 * The device only: the simulator has no faults to take (its "crash=test"
 * command exercises everything after the restart).
 */
#include "app_internal.h"
#include <stdarg.h>
#include <malloc.h>
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "power.h"
#include "psram_heap.h"

static void __attribute__((noreturn)) crash_restart(uint32_t kind, uint32_t pc)
{
    if (time_us_32() < 60u * 1000000u && ++watchdog_hw->scratch[3] > CRASH_EARLY_MAX) {
        hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
        for (;;) __asm volatile("bkpt #0");          /* it keeps happening at once: stop here, for a debugger */
    }
    crash_record(kind, pc);
    watchdog_reboot(0, 0, 0);
    for (;;) { }
}

/* The frame the core stacked when it took the fault: r0-r3, r12, lr, pc, xPSR. */
static void __attribute__((used, noreturn)) fault_c(const uint32_t *frame)
{
    crash_restart(CRASH_FAULT, frame[6]);
}

/* Replaces the SDK's weak handler (a breakpoint). Which stack the frame is on is in lr. */
void __attribute__((naked)) isr_hardfault(void)
{
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b fault_c\n");
}

/* The SDK's panic() comes here (PICO_PANIC_FUNCTION in platformio.ini): say why, then as a fault. */
void __attribute__((noreturn)) crash_panic(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("\n*** panic: "); vprintf(fmt, ap); printf("\n");
    va_end(ap);
    crash_restart(CRASH_PANIC, (uint32_t)(uintptr_t)__builtin_return_address(0));
}

/* ---- the watchdog ------------------------------------------------------------------
 *
 * Two layers. The chip's own watchdog restarts it when nothing has fed it for
 * WD_HW_MS. It is fed once a second from a timer interrupt, and only while the
 * main loop has turned within WD_STALE_MS (wd_beat()): a slow download or a
 * long repaint holds the loop for seconds and must not restart the panel, a
 * loop that has not come round in three minutes is not coming round.
 *
 *   - The loop stops with interrupts still running (the usual hang): the timer
 *     interrupt sees it, notes where the loop was (the pc it interrupted, into
 *     the scratch registers as for a fault) and restarts.
 *   - Everything stops, interrupts too: nobody feeds the chip's watchdog and
 *     it restarts the panel WD_HW_MS later. There is no pc for that one, only
 *     the loop's phase (g_keep).
 *
 * The interrupt is the highest priority there is, so that a hang inside
 * another interrupt handler is seen as well.
 */
#define WD_HW_MS     8000u
#define WD_STALE_MS  180000u
#define WD_TICK_US   1000000u

static int               s_wd_alarm = -1;
static volatile uint32_t s_wd_beat;
static bool              s_wd_fired;

static void __attribute__((used)) wd_tick(const uint32_t *frame)
{
    timer_hw->intr = 1u << s_wd_alarm;
    timer_hw->alarm[s_wd_alarm] = timer_hw->timerawl + WD_TICK_US;
    if (to_ms_since_boot(get_absolute_time()) - s_wd_beat < WD_STALE_MS) { watchdog_update(); return; }
    g_keep.lr = frame[5];
    crash_restart(CRASH_HANG, frame[6]);
}

/* As isr_hardfault: hand the frame the core stacked (where the loop was) to C. */
static void __attribute__((naked)) wd_isr(void)
{
    __asm volatile(
        "tst lr, #4\n"
        "ite eq\n"
        "mrseq r0, msp\n"
        "mrsne r0, psp\n"
        "b wd_tick\n");
}

bool wd_fired(void) { return s_wd_fired; }

void wd_start(void)
{
    /* The chip's watchdog timed out last time (nothing recorded a reason first)? */
    s_wd_fired = watchdog_enable_caused_reboot() && (watchdog_hw->scratch[1] & 0xFFFFFF00u) != CRASH_MAGIC;
    watchdog_hw->scratch[4] = 0;
    if (s_wd_fired && log_prev() && log_prev()->up_ms < 60000u) watchdog_hw->scratch[3]++;   /* as crash_restart counts its own */
    if (watchdog_hw->scratch[3] >= CRASH_EARLY_MAX) { printf("watchdog: off for this run, the panel kept restarting within a minute\n"); return; }
    s_wd_alarm = hardware_alarm_claim_unused(false);
    if (s_wd_alarm < 0) { printf("watchdog: no timer free; not started\n"); return; }
    s_wd_beat = to_ms_since_boot(get_absolute_time());
    uint irq = TIMER_ALARM_IRQ_NUM(timer_hw, s_wd_alarm);
    irq_set_exclusive_handler(irq, wd_isr);
    irq_set_priority(irq, PICO_HIGHEST_IRQ_PRIORITY);
    hw_set_bits(&timer_hw->inte, 1u << s_wd_alarm);
    irq_set_enabled(irq, true);
    timer_hw->alarm[s_wd_alarm] = timer_hw->timerawl + WD_TICK_US;
    watchdog_enable(WD_HW_MS, true);
    printf("watchdog: on (restarts a main loop stopped for %u s)\n", (unsigned)(WD_STALE_MS / 1000));
}

/* The boot ROM is about to restart the chip on a timer of its own (an update,
 * USB boot): feeding the watchdog now would put that restart off for ever. */
void wd_stop(void)
{
    if (s_wd_alarm < 0) return;
    irq_set_enabled(TIMER_ALARM_IRQ_NUM(timer_hw, s_wd_alarm), false);
    hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
    watchdog_hw->scratch[4] = 0;
}

/* The main loop turned. Every ten minutes it also leaves a line of vital signs
 * in the log, so that what led up to a restart can be read afterwards: memory
 * that only ever shrinks, a battery running down, WiFi fading. */
void wd_beat(void)
{
    static uint32_t s_health;
    uint32_t now = to_ms_since_boot(get_absolute_time());
    s_wd_beat = now;
    g_keep.up_ms = now;
    if (now - s_health < 600000u) return;
    s_health = now;
    struct mallinfo mi = mallinfo();
    extern char __StackLimit, __end__;
    printf("health: up %lu min, heap %u of %u used, psram heap %u free, wifi %d dBm, battery %.2f V%s\n",
           (unsigned long)(now / 60000u), (unsigned)mi.uordblks, (unsigned)(&__StackLimit - &__end__),
           (unsigned)psram_heap_free_bytes(), net_rssi(), (double)power_battery_v(), power_on_battery() ? " (on battery)" : "");
}
