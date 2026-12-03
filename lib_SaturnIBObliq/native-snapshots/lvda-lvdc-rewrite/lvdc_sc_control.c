/*
 * lvdc_sc_control.c — Phase A stub. See header for EDD references.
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
    (void)s;
    (void)DI9;
    (void)chi_cmd_rad;
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
}
