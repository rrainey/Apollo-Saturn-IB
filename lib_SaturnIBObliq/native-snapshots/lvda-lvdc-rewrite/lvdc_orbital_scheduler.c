/*
 * lvdc_orbital_scheduler.c — Phase A stub.
 * See header for the EDD §5.2 cadence table the full implementation
 * must satisfy.
 */

#include "lvdc_orbital_scheduler.h"

#include <stddef.h>
#include <string.h>

void lvdc_orbital_scheduler_reset(lvdc_orbital_scheduler_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
}

void lvdc_orbital_scheduler_step(lvdc_orbital_scheduler_state_t *s,
                                 double t4_sec,
                                 double BN_5_sec,
                                 lvdc_orbital_passes_t *out) {
    (void)s;
    (void)t4_sec;
    (void)BN_5_sec;
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
}
