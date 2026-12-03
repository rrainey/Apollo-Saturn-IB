/*
 * lvdc_orbital_timeline.c — Phase A stub.
 */

#include "lvdc_orbital_timeline.h"

#include <stddef.h>
#include <string.h>

void lvdc_orbital_timeline_reset(lvdc_orbital_timeline_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->current_row = -1;
}

void lvdc_orbital_timeline_step(
        lvdc_orbital_timeline_state_t *s,
        double t4_sec,
        const lvdc_orbital_params_t *params,
        const lvdc_orbital_timeline_row_t **row_out) {
    (void)s;
    (void)t4_sec;
    (void)params;
    if (row_out != NULL) {
        *row_out = NULL;
    }
}
