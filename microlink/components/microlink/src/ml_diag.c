/* redarc-rbus-esphome: remote access diagnostics (see ml_diag.h). */
#include "ml_diag.h"

#include <stdarg.h>
#include <stdio.h>
#include "esp_timer.h"

volatile bool ml_diag_on = false;
static volatile ml_diag_sink_t s_sink = NULL;

/* Rate limit, shared by every task. Races between tasks only make the count approximate. */
static volatile int64_t s_window_us = 0;
static volatile uint32_t s_in_window = 0;
static volatile uint32_t s_dropped = 0;

void ml_diag_set_sink(ml_diag_sink_t sink) { s_sink = sink; }

void ml_diag_set_enabled(bool on) {
    s_dropped = 0;
    ml_diag_on = on && s_sink != NULL;
}

void ml_diag_printf(const char *fmt, ...) {
    const ml_diag_sink_t sink = s_sink;
    if (!ml_diag_on || sink == NULL) return;

    const int64_t now = esp_timer_get_time();
    if (now - s_window_us >= 1000000) {
        const uint32_t dropped = s_dropped;
        s_window_us = now;
        s_in_window = 0;
        s_dropped = 0;
        if (dropped > 0) {
            char note[64];
            snprintf(note, sizeof(note), "%lu lines left out (more than %d a second)",
                     (unsigned long)dropped, ML_DIAG_MAX_PER_SEC);
            sink(note);
        }
    }
    if (s_in_window >= ML_DIAG_MAX_PER_SEC) {
        s_dropped++;
        return;
    }
    s_in_window++;

    char line[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    sink(line);
}
