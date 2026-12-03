/*
 * lvdc_orbital_scheduler.c — EDD §5.2 cadence boundary detector.
 * See header for scope and the BN_5 gate.
 */

#include "lvdc_orbital_scheduler.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* Sentinel: before the first in-mode step, t4_prev_sec is held at
 * a value smaller than any BN_5-relative time the scheduler will
 * ever see. On the first in-mode step we detect it and fire every
 * boundary once so §5.3 initialization can run atomically. */
#define T4_PREV_UNSET   (-1.0)

static bool crossed_boundary(double t_rel_sec,
                             double t_rel_prev_sec,
                             double period_sec) {
    const double now_floor  = floor(t_rel_sec / period_sec);
    const double prev_floor = floor(t_rel_prev_sec / period_sec);
    return now_floor > prev_floor;
}

void lvdc_orbital_scheduler_reset(lvdc_orbital_scheduler_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->t4_prev_sec = T4_PREV_UNSET;
}

void lvdc_orbital_scheduler_step(lvdc_orbital_scheduler_state_t *s,
                                 double t4_sec,
                                 double BN_5_sec,
                                 lvdc_orbital_passes_t *out) {
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    if (s == NULL) return;

    /* Pre-TB4 and pre-BN_5: no passes. Keep t4_prev_sec at the
     * sentinel so the first in-mode step fires every boundary. */
    if (!(t4_sec >= BN_5_sec)) {
        return;
    }

    const double t_rel_sec = t4_sec - BN_5_sec;

    if (!s->orbital_mode_active) {
        /* First in-mode step (§5.3). Fire every pass so orbit
         * initialize, extrapolation, nav, and telemetry acquisition
         * all pick up the §5.3 state copy on the same tick. */
        if (out != NULL) {
            out->guidance_1hz   = true;
            out->gimbal_read_4s = true;
            out->nav_8s         = true;
            out->telem_8s       = true;
        }
        s->orbital_mode_active = true;
        s->t4_prev_sec = t_rel_sec;
        return;
    }

    /* Steady state: each boundary fires once per integer multiple
     * of its period (relative to BN_5). */
    if (out != NULL) {
        out->guidance_1hz =
            crossed_boundary(t_rel_sec, s->t4_prev_sec, 1.0);
        out->gimbal_read_4s =
            crossed_boundary(t_rel_sec, s->t4_prev_sec, 4.0);
        out->nav_8s =
            crossed_boundary(t_rel_sec, s->t4_prev_sec, 8.0);
        out->telem_8s =
            crossed_boundary(t_rel_sec, s->t4_prev_sec, 8.0);
    }
    s->t4_prev_sec = t_rel_sec;
}
