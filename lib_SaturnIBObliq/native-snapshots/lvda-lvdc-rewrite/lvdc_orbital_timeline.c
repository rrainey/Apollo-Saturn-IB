/*
 * lvdc_orbital_timeline.c — T4 attitude-timeline sequencer.
 * See header for scope. Rows are walked in index order; we assume
 * `t_rel_sec` is non-decreasing across active rows (callers that
 * build the table must honor that).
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
    if (row_out != NULL) *row_out = NULL;
    if (s == NULL || params == NULL) return;

    s->mode_changed = false;

    /* Advance through as many rows as T4 has crossed. In the normal
     * case this advances at most one row per tick, but a scheduler
     * glitch or a wide dt should not leave the walker stuck. */
    int next = s->current_row + 1;
    while (next < LVDC_ORBITAL_TIMELINE_ROWS
           && params->timeline[next].active
           && t4_sec >= params->timeline[next].t_rel_sec) {
        s->current_row = next;
        s->mode_changed = true;
        next++;
    }

    if (row_out != NULL && s->current_row >= 0) {
        *row_out = &params->timeline[s->current_row];
    }
}
