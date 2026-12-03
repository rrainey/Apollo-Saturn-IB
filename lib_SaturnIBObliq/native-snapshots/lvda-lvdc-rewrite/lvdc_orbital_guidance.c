/*
 * lvdc_orbital_guidance.c — EDD §5.5 orbital guidance.
 *
 * Phase B scope: §5.5.1 χ Freeze.
 *   On the mode-change edge into CHI_FREEZE, capture the current
 *   gimbal command via `lvdc_orbital_guidance_set_mode`. The step
 *   function then returns that captured value every pass, holding
 *   attitude inertially (EDD Part II Table 1-1 at T4+0.0).
 *
 * Other modes remain stubbed. §5.5.3 Track Local Reference and
 * §5.5.2 Inertial Attitude Hold land in Phase C.
 */

#include "lvdc_orbital_guidance.h"

#include <stddef.h>
#include <string.h>

void lvdc_orbital_guidance_reset(lvdc_orbital_guidance_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->mode = LVDC_ORB_MODE_CHI_FREEZE;
}

void lvdc_orbital_guidance_set_mode(lvdc_orbital_guidance_state_t *s,
                                    lvdc_orbital_mode_t mode,
                                    const double chi_last_rad[3]) {
    if (s == NULL) return;
    s->mode = mode;

    /* §5.5.1: "Set guidance commands and minor loop guidance commands
     * to the gimbal angles on the first pass only." Capture here;
     * step() emits the captured value on every subsequent call. */
    if (mode == LVDC_ORB_MODE_CHI_FREEZE && chi_last_rad != NULL) {
        s->chi_frozen_rad[0] = chi_last_rad[0];
        s->chi_frozen_rad[1] = chi_last_rad[1];
        s->chi_frozen_rad[2] = chi_last_rad[2];
        s->frozen = 1;
    }
}

void lvdc_orbital_guidance_step(
        lvdc_orbital_guidance_state_t *s,
        const double X_S[3],
        const double V_S[3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]) {
    (void)X_S;
    (void)V_S;
    (void)row;

    if (s == NULL) {
        if (chi_out_rad != NULL) {
            chi_out_rad[0] = chi_out_rad[1] = chi_out_rad[2] = 0.0;
        }
        return;
    }

    switch (s->mode) {
    case LVDC_ORB_MODE_CHI_FREEZE:
        if (chi_out_rad != NULL) {
            if (s->frozen) {
                chi_out_rad[0] = s->chi_frozen_rad[0];
                chi_out_rad[1] = s->chi_frozen_rad[1];
                chi_out_rad[2] = s->chi_frozen_rad[2];
            } else {
                /* Freeze entered without a capture (should not
                 * happen when the dispatcher calls set_mode on
                 * the edge). Emit zero to make the omission
                 * visible in downstream telemetry. */
                chi_out_rad[0] = chi_out_rad[1] = chi_out_rad[2] = 0.0;
            }
        }
        s->chi_rad[0] = chi_out_rad ? chi_out_rad[0] : 0.0;
        s->chi_rad[1] = chi_out_rad ? chi_out_rad[1] : 0.0;
        s->chi_rad[2] = chi_out_rad ? chi_out_rad[2] : 0.0;
        break;

    case LVDC_ORB_MODE_INERTIAL_HOLD:
    case LVDC_ORB_MODE_TRACK_LOCAL_REF:
    case LVDC_ORB_MODE_INERTIAL_HOLD_OF_LR:
    default:
        /* Phase C work. For now emit the frozen value so the
         * caller never sees a mode-change transient. */
        if (chi_out_rad != NULL) {
            chi_out_rad[0] = s->frozen ? s->chi_frozen_rad[0] : 0.0;
            chi_out_rad[1] = s->frozen ? s->chi_frozen_rad[1] : 0.0;
            chi_out_rad[2] = s->frozen ? s->chi_frozen_rad[2] : 0.0;
        }
        break;
    }
}
