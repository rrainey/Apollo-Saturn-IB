/*
 * lvdc_orbital_nav.h — orbital-phase navigation (EDD §5.3, §5.4).
 *
 * At T4 + BN_5 the LVDC copies the last boost nav state into the
 * orbital navigator (§5.3) and begins an 8-second Scarborough
 * predict-correct integration (§5.4.1 Eqs. 5.4.2-5.4.7). Between
 * nav passes, position is extrapolated at the guidance rate
 * (Eq. 5.4.1) so the §5.5 guidance always sees a current estimate
 * of R_OG.
 *
 * Phase D scope: gravity-only. Drag acceleration (Eqs. 5.4.8-13)
 * requires the PRA-63 atmosphere polynomial and is deferred. The
 * SAV truncation-bit carry-overs (ΔR_SAV, ΔV_SAV) are set to zero
 * because the rewrite uses IEEE-754 doubles rather than the
 * LVDC's fixed-point arithmetic.
 *
 * All vectors are in the plumbline (S) frame, consistent with the
 * boost nav state in lvdc_nav.
 */

#ifndef LVDC_ORBITAL_NAV_H
#define LVDC_ORBITAL_NAV_H

#include "lvdc_params.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double X[3];        /* Position at end of last 8-s cycle (m). */
    double V[3];        /* Velocity at end of last 8-s cycle (m/s). */
    double A[3];        /* Total accel at end of last 8-s cycle (m/s²). */
    double R;           /* |X|, m. */
    double V_mag;       /* |V|, m/s. */
    double R_OG[3];     /* Eq. 5.4.1 extrapolated position (m). */
    int    initialized; /* 1 after the §5.3 state copy at T4+BN_5. */
} lvdc_orbital_nav_state_t;

/* Reset the orbital navigator. Called from LVDA_LVDC_init. */
void lvdc_orbital_nav_reset(lvdc_orbital_nav_state_t *s);

/* EDD §5.3 — copy the last boost navigation values. Call once on
 * the first orbital nav pass (T4 + BN_5).
 *
 *   X_S  : boost nav position (plumbline frame, m).
 *   V_S  : boost nav velocity (plumbline frame, m/s). Caller sums
 *          V_m + V_0 + V_Sg per Eq. 4.3.5.
 *   G_S  : boost nav gravity acceleration (plumbline frame, m/s²).
 *          Used as the §5.4 "(A)_{t-8}" seed so the first predict-
 *          correct cycle starts from a clean state.
 */
void lvdc_orbital_nav_initialize(lvdc_orbital_nav_state_t *s,
                                 const double X_S[3],
                                 const double V_S[3],
                                 const double G_S[3]);

/* EDD §5.4.1 Eqs. 5.4.2-5.4.7 — one 8-second Scarborough predict-
 * correct step.
 *
 *   p : mission presets. Gravity uses lvdc_nav_compute_gravity with
 *       boost_mode = false so the full S34/P34 zonal harmonics
 *       participate (§5.4.2.1).
 */
void lvdc_orbital_nav_integrate_8s(lvdc_orbital_nav_state_t *s,
                                   const lvdc_params_t *p);

/* EDD Eq. 5.4.1 — extrapolate position for the guidance rate:
 *   R_OG = R_t + T_SON * V_t
 *
 *   T_SON_sec : elapsed time since the last nav pass, seconds.
 *
 * Phase D guidance reads s->R_OG. Before the first integration
 * pass (initialized but not yet integrated), R_OG = X. */
void lvdc_orbital_nav_extrapolate(lvdc_orbital_nav_state_t *s,
                                  double T_SON_sec);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_NAV_H */
