/*
 * lvdc_sc_control.c — EDD §5.5.5 snapshot-and-hold S/C Control.
 * See header for scope and the deferred §5.5.5.1/.2 and §5.5.6 work.
 */

#include "lvdc_sc_control.h"

#include <stddef.h>
#include <string.h>

void lvdc_sc_control_reset(lvdc_sc_control_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
}

void lvdc_sc_control_step(lvdc_sc_control_state_t *s,
                          bool DI9,
                          const double chi_cmd_rad[3],
                          lvdc_sc_control_outputs_t *out) {
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    if (s == NULL) return;

    /* Rising edge — snapshot the current command (§5.5.5). */
    if (DI9 && !s->prev_DI9) {
        if (chi_cmd_rad != NULL) {
            s->chi_frozen_rad[0] = chi_cmd_rad[0];
            s->chi_frozen_rad[1] = chi_cmd_rad[1];
            s->chi_frozen_rad[2] = chi_cmd_rad[2];
        }
        s->sc_control_active = true;
    }

    /* Falling edge — release control. The full §5.5.5.1/.2
     * reconstruction is deferred; for now the dispatcher resumes
     * the preprogrammed attitude timeline from wherever it is. */
    if (!DI9 && s->prev_DI9) {
        s->sc_control_active = false;
    }

    s->prev_DI9 = DI9;

    if (out != NULL) {
        out->sc_control_active = s->sc_control_active;
        out->mc27_grf          = s->grf_latched;
        out->out_D04           = s->grf_latched;
        out->out_D06           = s->grf_latched;
        if (s->sc_control_active) {
            out->override_chi   = true;
            out->chi_out_rad[0] = s->chi_frozen_rad[0];
            out->chi_out_rad[1] = s->chi_frozen_rad[1];
            out->chi_out_rad[2] = s->chi_frozen_rad[2];
        }
    }
}
