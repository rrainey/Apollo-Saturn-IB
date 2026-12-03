/*
 * lvdc_orbital_scheduler.h — orbital-mode processing-rate
 * scheduler (EDD §5.2).
 *
 * The orbital mode runs several functions at different rates:
 *
 *   Minor loop                 10 Hz
 *   Minor loop support          1 Hz
 *   Orbital guidance            1 Hz
 *   Position extrapolation      1 Hz
 *   Discrete processing         1 Hz
 *   Gimbal angle read            0.25 Hz   (every 4 s)
 *   Orbital navigation           0.125 Hz  (every 8 s)
 *   Telemetry acquisition/loss   0.125 Hz  (every 8 s)
 *
 * Per §5.2, the once-per-second functions "may be late by the
 * amount of time required to process the once-per-8-second
 * functions". The scheduler keeps a single tick counter rebased
 * on T4 and raises the corresponding fresh-pass flag when each
 * cadence boundary crosses.
 *
 * Phase A: the scheduler is a stub. It builds its state struct
 * and exposes the step signature. No pass flags fire yet.
 */

#ifndef LVDC_ORBITAL_SCHEDULER_H
#define LVDC_ORBITAL_SCHEDULER_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* True from the first step at or after (T4 + BN_5_sec). */
    bool orbital_mode_active;

    /* Previous-tick elapsed T4 time, in seconds, used to detect
     * cadence-boundary crossings. */
    double t4_prev_sec;
} lvdc_orbital_scheduler_state_t;

/* Per-step pass flags. Raised when the current tick is the first
 * one at or after each cadence boundary. */
typedef struct {
    bool minor_loop;        /* 10 Hz */
    bool guidance_1hz;      /* 1 Hz orbital guidance + extrap + discretes */
    bool gimbal_read_4s;    /* 0.25 Hz gimbal angle read */
    bool nav_8s;            /* 0.125 Hz orbital navigation */
    bool telem_8s;          /* 0.125 Hz acquisition/loss */
} lvdc_orbital_passes_t;

/* Reset scheduler state. Called from LVDA_LVDC_init. */
void lvdc_orbital_scheduler_reset(lvdc_orbital_scheduler_state_t *s);

/* Step the scheduler one dispatcher tick.
 *
 *   t4_sec   : elapsed time in time base 4 (zero before T4 latch).
 *   BN_5_sec : boost-to-orbital switch offset (EDD §5.1).
 *   out      : filled with the pass flags fired on this tick.
 *
 * Phase A behaviour: always clears `out` and does not touch state.
 * Phase B.4 implements the cadence boundaries and the BN_5 gate.
 */
void lvdc_orbital_scheduler_step(lvdc_orbital_scheduler_state_t *s,
                                 double t4_sec,
                                 double BN_5_sec,
                                 lvdc_orbital_passes_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_SCHEDULER_H */
