/*
 * lvdc_orbital_scheduler.h — orbital-mode processing-rate
 * scheduler (EDD §5.2).
 *
 * The orbital mode runs several functions at different rates:
 *
 *   Minor loop                 10 Hz   (post-BN_5; 25 Hz pre-BN_5)
 *   Minor loop support          1 Hz
 *   Orbital guidance            1 Hz   (post-BN_5)
 *   Position extrapolation      1 Hz
 *   Discrete processing         1 Hz
 *   Gimbal angle read            0.25 Hz   (every 4 s)
 *   Orbital navigation           0.125 Hz  (every 8 s)
 *   Telemetry acquisition/loss   0.125 Hz  (every 8 s)
 *
 * Per §5.2, the once-per-second functions "may be late by the
 * amount of time required to process the once-per-8-second
 * functions". The scheduler emits per-tick pass flags; the
 * dispatcher owns the order.
 *
 * Pre-BN_5 (T4+0 to T4+BN_5) the EDD §5.5 narrative says orbital
 * guidance "must be substituted for the boost guidance calculations
 * in the boost major loop sequence". The dispatcher wires orbital
 * guidance into the boost BML gate in that window; this scheduler
 * does not emit pass flags before `orbital_mode_active` latches.
 *
 * All cadences are referenced to T4 = 0 (not to wall-clock).
 */

#ifndef LVDC_ORBITAL_SCHEDULER_H
#define LVDC_ORBITAL_SCHEDULER_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    /* True from the first step with T4 >= BN_5 (EDD §5.3). Latched. */
    bool orbital_mode_active;

    /* Previous-tick T4 time, in seconds. Negative before T4 latch
     * so the first in-mode step reliably fires every boundary. */
    double t4_prev_sec;
} lvdc_orbital_scheduler_state_t;

/* Per-step pass flags. Each is true only on the dispatcher tick
 * that crosses the corresponding cadence boundary; false between
 * crossings. Callers should not assume more than one tick of
 * dwell on any flag. */
typedef struct {
    bool guidance_1hz;      /* 1 Hz orbital guidance + extrapolation
                             * + discrete processing (§5.2 group). */
    bool gimbal_read_4s;    /* 0.25 Hz gimbal-angle read for nav. */
    bool nav_8s;            /* 0.125 Hz §5.4 integration pass. */
    bool telem_8s;          /* 0.125 Hz §5.6 acquisition / loss. */
} lvdc_orbital_passes_t;

/* Reset scheduler state. Called from LVDA_LVDC_init. */
void lvdc_orbital_scheduler_reset(lvdc_orbital_scheduler_state_t *s);

/* Step the scheduler one dispatcher tick.
 *
 *   t4_sec   : elapsed time in time base 4; 0 before TB4 latch.
 *   BN_5_sec : boost-to-orbital switch offset (EDD §5.3). AS-205:
 *              15.0 per EDD Part II Table 1-1.
 *   out      : filled with the pass flags fired on this tick.
 *
 * Behaviour:
 *   - Before T4 >= BN_5: `out` is cleared. The dispatcher runs
 *     orbital guidance from the boost BML gate during T4+0 to
 *     T4+BN_5 (§5.5).
 *   - On the first in-mode tick: all four pass flags fire so the
 *     §5.3 "orbit initialize" work happens on the same step.
 *   - After that: each flag fires on the tick that crosses the
 *     next integer multiple of its period (1, 4, 8 seconds) past
 *     BN_5.
 */
void lvdc_orbital_scheduler_step(lvdc_orbital_scheduler_state_t *s,
                                 double t4_sec,
                                 double BN_5_sec,
                                 lvdc_orbital_passes_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_SCHEDULER_H */
