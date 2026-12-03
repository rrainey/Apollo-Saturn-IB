/*
 * lvdc_orbital_guidance.c — EDD §5.5 orbital guidance.
 *
 * Implemented modes:
 *   §5.5.1 χ Freeze           — capture-and-hold (Phase B).
 *   §5.5.3 Track Local Ref    — Eqs. 5.5.2-5.5.6 + 4.4.85-87
 *                                (Phase C).
 *
 * §5.5.2 Inertial Attitude Hold and §5.5.4 Inertial Hold of Local
 * Reference emit the frozen value today and remain for later work.
 */

#include "lvdc_orbital_guidance.h"

#include "lvdc_igm_frames.h"
#include "lvdc_igm_output.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* EDD §4.4.2.2 / §5.5.3 — chi_z (yaw) is clamped to ±45° to keep
 * the middle gimbal away from its physical stops. */
#define CHI_Z_LIMIT_RAD   (M_PI / 4.0)

static double clamp(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double deg2rad(double deg) { return deg * (M_PI / 180.0); }

void lvdc_orbital_guidance_reset(lvdc_orbital_guidance_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->mode = LVDC_ORB_MODE_CHI_FREEZE;
}

void lvdc_orbital_guidance_set_mode(lvdc_orbital_guidance_state_t *s,
                                    lvdc_orbital_mode_t mode,
                                    const double chi_last_rad[3]) {
    if (s == NULL) return;
    s->mode = mode;

    /* §5.5.1: "Set guidance commands and minor loop guidance commands
     * to the gimbal angles on the first pass only." Capture here;
     * step() emits the captured value on every subsequent call. */
    if (mode == LVDC_ORB_MODE_CHI_FREEZE && chi_last_rad != NULL) {
        s->chi_frozen_rad[0] = chi_last_rad[0];
        s->chi_frozen_rad[1] = chi_last_rad[1];
        s->chi_frozen_rad[2] = chi_last_rad[2];
        s->frozen = 1;
    }
}

/* EDD §5.5.3 Eqs. 5.5.2-5.5.6: Track Local Reference.
 *
 * Writes chi_X, chi_Y, chi_Z gimbal commands (radians) into out.
 * Caller guarantees row != NULL and MS4 valid. Public via the
 * lvdc_orbital_track_local_ref() wrapper at the bottom of this
 * file so sc_control (§5.5.5.2) can reuse it. */
static void track_local_ref(const double X_S[3],
                            double MS4[3][3],
                            const lvdc_orbital_timeline_row_t *row,
                            double out_rad[3]) {
    /* Eq. 5.5.2 — R_4 = [MS4] R_S. */
    double R_4[3];
    lvdc_igm_matvec3(MS4, X_S, R_4);

    /* Eq. 5.5.3 — target-plane radius (in-plane magnitude). */
    const double R_4_tp = sqrt(R_4[0] * R_4[0] + R_4[2] * R_4[2]);
    if (R_4_tp <= 0.0) {
        /* Degenerate: collapse to the freeze preset. */
        out_rad[0] = out_rad[1] = out_rad[2] = 0.0;
        return;
    }
    const double neg_X4_over_R = -R_4[0] / R_4_tp;
    const double neg_Z4_over_R = -R_4[2] / R_4_tp;

    /* Preset in-plane angle alpha_IP (chi_Y_deg field) and
     * out-of-plane angle chi_z4 (chi_Z_deg field). */
    const double alpha_IP_rad = deg2rad(row->chi_Y_deg);
    const double chi_z4_rad   = deg2rad(row->chi_Z_deg);
    const double SPITCH = sin(alpha_IP_rad);
    const double CPITCH = cos(alpha_IP_rad);

    /* Eq. 5.5.4 — sin/cos of chi_y4. */
    const double s_chi_y4 = SPITCH * neg_Z4_over_R
                          + CPITCH * neg_X4_over_R;
    const double c_chi_y4 = CPITCH * neg_Z4_over_R
                          - SPITCH * neg_X4_over_R;
    const double chi_y4_rad = atan2(s_chi_y4, c_chi_y4);

    /* Eqs. 4.4.85-87 — convert (chi_y4, chi_z4) to gimbal commands
     * in the plumbline frame. SMCY = SMCZ = 0 during orbital mode
     * per Part II Table 1-1 at T4+0. */
    double F_prime_S[3];
    lvdc_igm_thrust_vector_S(MS4, chi_y4_rad, chi_z4_rad, F_prime_S);
    const double chi_y_rad = lvdc_igm_chi_y_final(F_prime_S, 0.0);
    const double chi_z_rad_unclamped =
                              lvdc_igm_chi_z_final(F_prime_S, 0.0);

    /* §5.5.3: chi_Z clamp to ±45°. */
    const double chi_z_rad = clamp(chi_z_rad_unclamped,
                                   -CHI_Z_LIMIT_RAD,
                                    CHI_Z_LIMIT_RAD);

    /* Eq. 5.5.6 — chi_X = ROLLA (preset). */
    out_rad[0] = deg2rad(row->chi_X_deg);
    out_rad[1] = chi_y_rad;
    out_rad[2] = chi_z_rad;
}

void lvdc_orbital_guidance_step(
        lvdc_orbital_guidance_state_t *s,
        const double X_S[3],
        const double V_S[3],
        double MS4[3][3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]) {
    (void)V_S;

    if (s == NULL) {
        if (chi_out_rad != NULL) {
            chi_out_rad[0] = chi_out_rad[1] = chi_out_rad[2] = 0.0;
        }
        return;
    }

    double chi_local[3] = { 0.0, 0.0, 0.0 };

    switch (s->mode) {
    case LVDC_ORB_MODE_CHI_FREEZE:
        if (s->frozen) {
            chi_local[0] = s->chi_frozen_rad[0];
            chi_local[1] = s->chi_frozen_rad[1];
            chi_local[2] = s->chi_frozen_rad[2];
        }
        /* Omitted freeze capture → zeros, visible in telemetry. */
        break;

    case LVDC_ORB_MODE_TRACK_LOCAL_REF:
        if (X_S != NULL && MS4 != NULL && row != NULL) {
            track_local_ref(X_S, MS4, row, chi_local);
        } else if (s->frozen) {
            /* Degenerate inputs — hold the frozen value. */
            chi_local[0] = s->chi_frozen_rad[0];
            chi_local[1] = s->chi_frozen_rad[1];
            chi_local[2] = s->chi_frozen_rad[2];
        }
        break;

    case LVDC_ORB_MODE_INERTIAL_HOLD:
    case LVDC_ORB_MODE_INERTIAL_HOLD_OF_LR:
    default:
        /* Not yet implemented — emit the frozen value so the
         * caller does not see a transient. */
        if (s->frozen) {
            chi_local[0] = s->chi_frozen_rad[0];
            chi_local[1] = s->chi_frozen_rad[1];
            chi_local[2] = s->chi_frozen_rad[2];
        }
        break;
    }

    if (chi_out_rad != NULL) {
        chi_out_rad[0] = chi_local[0];
        chi_out_rad[1] = chi_local[1];
        chi_out_rad[2] = chi_local[2];
    }
    s->chi_rad[0] = chi_local[0];
    s->chi_rad[1] = chi_local[1];
    s->chi_rad[2] = chi_local[2];
}

/* Public wrapper for the §5.5.3 math. Allows sc_control to reuse
 * it when §5.5.5.2 reconstructs a post-S/C-control TLR preset. */
void lvdc_orbital_track_local_ref(
        const double X_S[3],
        double MS4[3][3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]) {
    if (X_S == NULL || MS4 == NULL || row == NULL
        || chi_out_rad == NULL) {
        if (chi_out_rad != NULL) {
            chi_out_rad[0] = chi_out_rad[1] = chi_out_rad[2] = 0.0;
        }
        return;
    }
    track_local_ref(X_S, MS4, row, chi_out_rad);
}
