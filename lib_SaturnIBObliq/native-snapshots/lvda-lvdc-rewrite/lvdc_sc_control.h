/*
 * lvdc_sc_control.h — Spacecraft Control (S/C Control) state machine
 * (EDD §5.5.5, §5.5.5.1, §5.5.5.2, §5.5.6).
 *
 * Interface between the LVDC and the CSM FCC for manual takeover of
 * the S-IVB + payload stack. The EDD defines:
 *
 *   DI9  (input)  — "S/C Control of Saturn". Logic 1 = S/C has FCC.
 *   D04  (output) — Guidance Reference Failure, discrete A.
 *   D06  (output) — Guidance Reference Failure, discrete B.
 *   MC27 bit 12   — mirrors DI9 latched.
 *   MC27 bit 15   — GRF detected.
 *   MC27 bit 16   — Track Local Reference After S/C Control active.
 *   MC27 bit 17   — Inertial Hold After S/C Control active.
 *
 * On a rising edge of DI9 the LVDC must freeze the current gimbal
 * angles (Eq. 5.5.7) and clear the minor-loop χ rates so the attitude
 * controller does not drive the vehicle against the crew input. The
 * GRF path (§5.5.6) is hardware-driven and overrides crew control.
 *
 * Phase A: state struct + reset + step signature. The step is a
 * stub. Phase E wires DI9 from the shim global and implements the
 * freeze. Full §5.5.5.1/5.5.5.2 reconstruction stays deferred.
 */

#ifndef LVDC_SC_CONTROL_H
#define LVDC_SC_CONTROL_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool prev_DI9;              /* Previous tick, for rising-edge detect. */
    bool sc_control_active;     /* Latched while DI9 = 1. */
    bool grf_latched;           /* Set and never cleared once GRF fires. */
    double chi_frozen_rad[3];   /* Gimbal angles captured at takeover. */
} lvdc_sc_control_state_t;

typedef struct {
    bool sc_control_active;     /* Drives MC27 bit 12. */
    bool mc27_grf;              /* Drives MC27 bit 15. */
    bool out_D04;               /* GRF discrete A. */
    bool out_D06;               /* GRF discrete B. */
} lvdc_sc_control_outputs_t;

/* Reset S/C Control state. Called from LVDA_LVDC_init. */
void lvdc_sc_control_reset(lvdc_sc_control_state_t *s);

/* One scheduler pass. Must run at the 1 Hz discrete-processing
 * cadence (§5.2) once the orbital mode is active. Before BN_5 the
 * dispatcher may still call this, but the caller supplies DI9 = 0.
 *
 *   DI9           : discrete input 9 (S/C Control of Saturn).
 *   chi_cmd_rad   : current gimbal command; captured on DI9 rising
 *                   edge for the freeze.
 *   out           : MC27 bits and D04/D06 for publication.
 *
 * Phase A: stub. Clears out; does not touch state.
 */
void lvdc_sc_control_step(lvdc_sc_control_state_t *s,
                          bool DI9,
                          const double chi_cmd_rad[3],
                          lvdc_sc_control_outputs_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_SC_CONTROL_H */
