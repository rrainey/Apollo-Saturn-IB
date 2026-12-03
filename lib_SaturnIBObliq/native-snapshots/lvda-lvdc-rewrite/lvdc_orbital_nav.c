/*
 * lvdc_orbital_nav.c — EDD §5.3 orbit initialization + §5.4.1
 * Scarborough predict-correct integration (gravity only).
 *
 * The SAV truncation-bit carry-overs (ΔR_SAV, ΔV_SAV from Eq. 5.4.6)
 * exist to recover fractional-bit precision in the LVDC's fixed-
 * point arithmetic. The rewrite uses IEEE-754 doubles so both are
 * identically zero and the Eq. 5.4.6 SAV terms drop out.
 */

#include "lvdc_orbital_nav.h"

#include "lvdc_nav.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* Compute gravity at position X using the full orbital model
 * (S34/P34 zonal harmonics active, §5.4.2.1). */
static void gravity_at(const double X[3],
                       const lvdc_params_t *p,
                       double G[3]) {
    lvdc_nav_compute_gravity(X, p, false, G);
}

static double vec3_mag(const double v[3]) {
    return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

void lvdc_orbital_nav_reset(lvdc_orbital_nav_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
}

void lvdc_orbital_nav_initialize(lvdc_orbital_nav_state_t *s,
                                 const double X_S[3],
                                 const double V_S[3],
                                 const double G_S[3]) {
    if (s == NULL || X_S == NULL || V_S == NULL || G_S == NULL) return;
    for (int i = 0; i < 3; i++) {
        s->X[i]    = X_S[i];
        s->V[i]    = V_S[i];
        s->A[i]    = G_S[i];          /* Drag = 0 in Phase D. */
        s->R_OG[i] = X_S[i];
    }
    s->R     = vec3_mag(s->X);
    s->V_mag = vec3_mag(s->V);
    s->initialized = 1;
}

void lvdc_orbital_nav_integrate_8s(lvdc_orbital_nav_state_t *s,
                                   const lvdc_params_t *p) {
    if (s == NULL || p == NULL || !s->initialized) return;

    /* Rename for readability. Eq. 5.4.2-6 reference the "t-8"
     * state (start of cycle) and the "t-4" midpoint. */
    const double *R_m8 = s->X;          /* (R)_{t-8} */
    const double *V_m8 = s->V;          /* (V)_{t-8} */
    const double *A_m8 = s->A;          /* (A)_{t-8} */

    /* Eq. 5.4.2 — midpoint predict. */
    double R_m4[3], V_m4[3];
    for (int i = 0; i < 3; i++) {
        R_m4[i] = R_m8[i] + 4.0 * V_m8[i] + 8.0 * A_m8[i];
        V_m4[i] = V_m8[i] + 4.0 * A_m8[i];
    }

    /* Eq. 5.4.3 — midpoint acceleration. */
    double A_m4[3];
    gravity_at(R_m4, p, A_m4);

    /* Eq. 5.4.4 — end-of-cycle predict. V_p participates in the
     * drag term A_D(R_p, V_p) when §5.4.2.2 lands; gravity-only
     * phase does not reference it, hence the (void) cast. */
    double R_p[3], V_p[3];
    for (int i = 0; i < 3; i++) {
        R_p[i] = R_m8[i] + 8.0 * V_m8[i] + 32.0 * A_m4[i];
        V_p[i] = V_m4[i] + 8.0 * A_m4[i];
    }
    (void)V_p;

    /* Eq. 5.4.5 — predicted-end acceleration. */
    double A_pred[3];
    gravity_at(R_p, p, A_pred);

    /* Eq. 5.4.6 — corrected end-of-cycle state. ΔR_SAV / ΔV_SAV
     * drop out at double precision. */
    double R_new[3], V_new[3];
    for (int i = 0; i < 3; i++) {
        const double dR =
            8.0 * V_m8[i]
            + (32.0 / 3.0) * (A_m8[i] + 2.0 * A_m4[i]);
        const double dV =
            (4.0 / 3.0) * (A_m8[i] + 4.0 * A_m4[i] + A_pred[i]);
        R_new[i] = R_m8[i] + dR;
        V_new[i] = V_m8[i] + dV;
    }

    /* Eq. 5.4.7 — final acceleration at the corrected state. */
    double A_new[3];
    gravity_at(R_new, p, A_new);

    for (int i = 0; i < 3; i++) {
        s->X[i]    = R_new[i];
        s->V[i]    = V_new[i];
        s->A[i]    = A_new[i];
        s->R_OG[i] = R_new[i];        /* Reset extrapolation base. */
    }
    s->R     = vec3_mag(s->X);
    s->V_mag = vec3_mag(s->V);
}

void lvdc_orbital_nav_extrapolate(lvdc_orbital_nav_state_t *s,
                                  double T_SON_sec) {
    if (s == NULL || !s->initialized) return;
    for (int i = 0; i < 3; i++) {
        s->R_OG[i] = s->X[i] + T_SON_sec * s->V[i];
    }
}
