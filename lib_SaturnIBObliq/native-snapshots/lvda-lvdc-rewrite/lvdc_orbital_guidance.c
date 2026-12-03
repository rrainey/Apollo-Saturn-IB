/*
 * lvdc_orbital_guidance.c — Phase A stub. See header for EDD refs.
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
    (void)s;
    (void)mode;
    (void)chi_last_rad;
}

void lvdc_orbital_guidance_step(
        lvdc_orbital_guidance_state_t *s,
        const double X_S[3],
        const double V_S[3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]) {
    (void)s;
    (void)X_S;
    (void)V_S;
    (void)row;
    if (chi_out_rad != NULL) {
        chi_out_rad[0] = 0.0;
        chi_out_rad[1] = 0.0;
        chi_out_rad[2] = 0.0;
    }
}
