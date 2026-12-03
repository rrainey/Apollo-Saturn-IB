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
 * Three behaviours:
 *
 *   1. DI9 high — snapshot-and-hold the current gimbal command.
 *      The orbital timeline and nav keep advancing; output stays
 *      frozen at the capture value. MC27 bit 12 set.
 *
 *   2. DI9 falling edge, nominal row = inertial-hold-type (§5.5.5.1):
 *      Freeze at the released gimbal angles until the next programmed
 *      maneuver fires. Eq. 5.5.7. MC27 bit 17 set.
 *
 *   3. DI9 falling edge, nominal row = TRACK_LOCAL_REF (§5.5.5.2):
 *      Reconstruct an in-plane angle alpha_LH from the released
 *      attitude (Eqs. 5.5.8-5.5.12), build a replacement row with
 *      SPITCH / CPITCH / SYAW / CYAW / ROLLA per Eq. 5.5.13, then
 *      run §5.5.3 math with it until the next programmed maneuver.
 *      MC27 bit 16 set.
 *
 * The §5.5.6 GRF hardware path (D04/D06 + bit 15) stays deferred.
 */

#ifndef LVDC_SC_CONTROL_H
#define LVDC_SC_CONTROL_H

#include <stdbool.h>

#include "lvdc_orbital_params.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Post-S/C-control hold mode. Tracked so the right MC27 bit fires
 * and so the step function knows which math to run between DI9
 * release and the next programmed-timeline maneuver. */
typedef enum {
    LVDC_SC_PR_NONE          = 0,
    LVDC_SC_PR_INERTIAL_HOLD = 1,   /* §5.5.5.1, bit 17 */
    LVDC_SC_PR_TRACK_LOCAL_REF = 2  /* §5.5.5.2, bit 16 */
} lvdc_sc_post_release_mode_t;

typedef struct {
    bool   prev_DI9;            /* Previous tick, for edge detect. */
    bool   sc_control_active;   /* Latched while DI9 = 1. */
    bool   grf_latched;         /* Set and never cleared once GRF fires. */
    double chi_frozen_rad[3];   /* Captured on DI9 rising edge. */

    lvdc_sc_post_release_mode_t post_release_mode;
    /* §5.5.5.1: angles captured at release for inertial hold. */
    double chi_hold_rad[3];
    /* §5.5.5.2: replacement timeline row with reconstructed α_LH /
     * out-of-plane preset / ROLLA. Reused by lvdc_orbital_track_
     * local_ref each pass. */
    lvdc_orbital_timeline_row_t effective_row;
} lvdc_sc_control_state_t;

typedef struct {
    bool   sc_control_active;    /* MC27 bit 12. */
    bool   mc27_bit16_tlr_after_sc;     /* §5.5.5.2 active. */
    bool   mc27_bit17_inertial_after_sc;/* §5.5.5.1 active. */
    bool   mc27_grf;             /* MC27 bit 15. */
    bool   out_D04;              /* GRF discrete A. */
    bool   out_D06;              /* GRF discrete B. */
    bool   override_chi;         /* Caller must use chi_out_rad. */
    double chi_out_rad[3];
} lvdc_sc_control_outputs_t;

/* Reset S/C Control state. Called from LVDA_LVDC_init. */
void lvdc_sc_control_reset(lvdc_sc_control_state_t *s);

/* One scheduler pass. Must run at the 1 Hz discrete-processing
 * cadence (§5.2) once the orbital mode is active. Before BN_5 the
 * dispatcher may still call this with DI9 = 0 — the state machine
 * stays idle until the first rising edge.
 *
 *   DI9             : discrete input 9 (S/C Control of Saturn).
 *   chi_cmd_rad     : current guidance gimbal command, radians.
 *                      Snapshotted on the DI9 rising edge.
 *   theta_rad       : actual gimbal angles (ST-124M resolver reads),
 *                      radians. Captured on the DI9 falling edge for
 *                      the §5.5.5.1/.2 reconstruction.
 *   X_S             : current plumbline-frame position, m. Used by
 *                      §5.5.5.2 to compute phi_SO.
 *   MS4             : target-plane rotation. Passed through to
 *                      §5.5.3 math when post-SC TLR is active.
 *   nominal_row     : current programmed-timeline row at this tick.
 *                      Its mode decides §5.5.5.1 vs §5.5.5.2.
 *   row_advance_edge: true on the tick the programmed timeline
 *                      advances to a new row. Clears any post-
 *                      release state.
 *   out             : state bits and chi override for the dispatcher.
 */
void lvdc_sc_control_step(lvdc_sc_control_state_t *s,
                          bool DI9,
                          const double chi_cmd_rad[3],
                          const double theta_rad[3],
                          const double X_S[3],
                          double MS4[3][3],
                          const lvdc_orbital_timeline_row_t *nominal_row,
                          bool row_advance_edge,
                          lvdc_sc_control_outputs_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_SC_CONTROL_H */
