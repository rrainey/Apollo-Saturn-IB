/*
 * lvdc_orbital_nav.h — orbital-phase navigation (EDD §5.4).
 *
 * The orbital navigator integrates position and velocity in the
 * plumbline (S) frame at 8 s cadence using the modified Scarborough
 * predict-correct scheme (Eqs. 5.4.1-5.4.7). The acceleration model
 * includes gravity with the second, third and fourth zonal harmonics
 * (§5.4.2.1 / already in lvdc_nav_compute_gravity when boost_mode is
 * false) and atmospheric drag against the PRA-63 atmosphere (§5.4.2.2,
 * Eqs. 5.4.8-5.4.13).
 *
 * Phase A: the module carries a state struct and the three EDD-named
 * entry points (initialize, extrapolate 1 Hz, integrate 8 s). All
 * three are stubs. Phase D fills the integrator.
 */

#ifndef LVDC_ORBITAL_NAV_H
#define LVDC_ORBITAL_NAV_H

#ifdef __cplusplus
extern "C" {
#endif

/* Orbital navigator state. All vectors are in the plumbline (S)
 * frame to match boost nav (EDD §4.3). */
typedef struct {
    double X[3];        /* Position, m. Eq. 5.4.4 result. */
    double V[3];        /* Velocity, m/s. Eq. 5.4.6 result. */
    double A[3];        /* Acceleration, m/s^2. Eq. 5.4.7 result. */
    double R;           /* |X|, m. */
    double V_mag;       /* |V|, m/s. */
    int    initialized; /* 1 after the §5.3 state copy at T4+BN_5. */
} lvdc_orbital_nav_state_t;

/* Reset the orbital navigator. Called from LVDA_LVDC_init. */
void lvdc_orbital_nav_reset(lvdc_orbital_nav_state_t *s);

/* EDD §5.3 — copy the last boost navigation state at T4+BN_5.
 * Phase A: stub. */
void lvdc_orbital_nav_initialize(lvdc_orbital_nav_state_t *s,
                                 const double X_S[3],
                                 const double V_S[3],
                                 const double G_S[3]);

/* EDD §5.4 ¶1 — position extrapolation between 8 s nav passes,
 * fired at 1 Hz (§5.2). Phase A: stub. */
void lvdc_orbital_nav_extrapolate(lvdc_orbital_nav_state_t *s,
                                  double dt_sec);

/* EDD §5.4.1-5.4.7 — 8-second predict-correct integration.
 * Phase A: stub. */
void lvdc_orbital_nav_integrate_8s(lvdc_orbital_nav_state_t *s);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_NAV_H */
