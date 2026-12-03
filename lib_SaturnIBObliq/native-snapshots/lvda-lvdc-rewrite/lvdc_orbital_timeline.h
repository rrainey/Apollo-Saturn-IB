/*
 * lvdc_orbital_timeline.h — T4 attitude-timeline sequencer
 * (EDD §5.5 + Part II Orbital Attitude Timeline).
 *
 * The sequencer walks the 5-slot preprogrammed timeline. At each
 * 1 Hz pass (§5.2) it checks whether the current T4 time has
 * crossed the next row's trigger. If so, it advances the row index
 * and emits a mode-change edge for the guidance layer.
 *
 * Phase A: state struct + step signature. Phase B fills the
 * body (walk the timeline, emit edges).
 */

#ifndef LVDC_ORBITAL_TIMELINE_H
#define LVDC_ORBITAL_TIMELINE_H

#include <stdbool.h>

#include "lvdc_orbital_params.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int current_row;          /* Index into timeline[], -1 before T4+0. */
    bool mode_changed;        /* Edge: true on the tick the row advances. */
} lvdc_orbital_timeline_state_t;

/* Reset timeline state. Called from LVDA_LVDC_init. */
void lvdc_orbital_timeline_reset(lvdc_orbital_timeline_state_t *s);

/* One scheduler pass. If the current T4 time crosses the next
 * active row's trigger, advance the row index and set
 * mode_changed on this tick only.
 *
 *   t4_sec   : elapsed time base 4, seconds.
 *   params   : holds the 5-slot timeline.
 *   row_out  : pointer to the current row inside params->timeline,
 *              or NULL if no row has fired yet.
 *
 * Phase A: stub. Leaves state alone and sets *row_out to NULL.
 */
void lvdc_orbital_timeline_step(
        lvdc_orbital_timeline_state_t *s,
        double t4_sec,
        const lvdc_orbital_params_t *params,
        const lvdc_orbital_timeline_row_t **row_out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_TIMELINE_H */
