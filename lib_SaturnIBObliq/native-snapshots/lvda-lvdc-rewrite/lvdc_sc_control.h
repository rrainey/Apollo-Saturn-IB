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
 * Phase E scope: inertial snapshot-and-hold on the DI9 rising edge.
 * While DI9 is high the module emits the snapshot so the attitude
 * pipeline ignores whatever the orbital timeline / guidance is
 * computing. On the falling edge the module clears sc_control_active;
 * the dispatcher resumes using the orbital guidance output and the
 * timeline continues from wherever it is.
 *
 * §5.5.5.1 / §5.5.5.2 (post-S/C-control reconstruction) and the
 * GRF path (§5.5.6, D04/D06) stay deferred.
 */

#ifndef LVDC_SC_CONTROL_H
#define LVDC_SC_CONTROL_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool   prev_DI9;            /* Previous tick, for edge detect. */
    bool   sc_control_active;   /* Latched while DI9 = 1. */
    bool   grf_latched;         /* Set and never cleared once GRF fires. */
    double chi_frozen_rad[3];   /* Gimbal angles captured at takeover. */
} lvdc_sc_control_state_t;

typedef struct {
    bool   sc_control_active;   /* Drives MC27 bit 12. */
    bool   mc27_grf;            /* Drives MC27 bit 15. */
    bool   out_D04;             /* GRF discrete A. */
    bool   out_D06;             /* GRF discrete B. */
    bool   override_chi;        /* True while the caller must use chi_out_rad. */
    double chi_out_rad[3];      /* Snapshot to drive the attitude pipeline. */
} lvdc_sc_control_outputs_t;

/* Reset S/C Control state. Called from LVDA_LVDC_init. */
void lvdc_sc_control_reset(lvdc_sc_control_state_t *s);

/* One scheduler pass. Must run at the 1 Hz discrete-processing
 * cadence (§5.2) once the orbital mode is active. Before BN_5 the
 * dispatcher may still call this with DI9 = 0 — the state machine
 * stays idle until the first rising edge.
 *
 *   DI9           : discrete input 9 (S/C Control of Saturn).
 *   chi_cmd_rad   : current guidance gimbal command. Snapshotted on
 *                   the DI9 rising edge; ignored on subsequent calls
 *                   while sc_control_active.
 *   out           : MC27 bits, GRF discretes, and the chi override.
 *
 * On the rising DI9 edge the snapshot captures chi_cmd_rad and
 * sc_control_active latches true. While true, out->override_chi is
 * true and out->chi_out_rad carries the snapshot. On the falling
 * edge sc_control_active clears; the dispatcher goes back to the
 * orbital guidance output.
 */
void lvdc_sc_control_step(lvdc_sc_control_state_t *s,
                          bool DI9,
                          const double chi_cmd_rad[3],
                          lvdc_sc_control_outputs_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_SC_CONTROL_H */
