/*
 * lvdc_sc_control.c — EDD §5.5.5 S/C Control state machine.
 *
 *   §5.5.5    : snapshot-and-hold while DI9 is high.
 *   §5.5.5.1  : inertial hold after DI9 release when the nominal
 *                maneuver is inertial-type (χ-Freeze, Inertial Hold,
 *                or Inertial Hold of Local Reference). Eq. 5.5.7.
 *   §5.5.5.2  : track local reference after DI9 release when the
 *                nominal maneuver is Track Local Reference. Eqs.
 *                5.5.8-5.5.13.
 *
 * Post-release state persists until the next programmed maneuver
 * fires (row_advance_edge), at which point the nominal timeline
 * resumes.
 */

#include "lvdc_sc_control.h"

#include "lvdc_igm_frames.h"
#include "lvdc_orbital_guidance.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

static double rad2deg(double rad) { return rad * (180.0 / M_PI); }

static bool is_inertial_type(lvdc_orbital_mode_t m) {
    return m == LVDC_ORB_MODE_CHI_FREEZE
        || m == LVDC_ORB_MODE_INERTIAL_HOLD
        || m == LVDC_ORB_MODE_INERTIAL_HOLD_OF_LR;
}

/* EDD §5.5.5.2 Eqs. 5.5.8-5.5.13 — reconstruct a TLR row from the
 * released gimbal angles θ' and the current vehicle position X_S.
 *
 * Eq. 5.5.9 : P_S = [cos θ'_y · cos θ'_z, sin θ'_z, -sin θ'_y · cos θ'_z]
 * Eq. 5.5.10: P_4 = [MS4] P_S
 * Eq. 5.5.11: sin χ_z4 = P_4y;  cos χ_z4 = sqrt(1 - sin²)
 * Eq. 5.5.12: phi_SO = atan2(Z_4, X_4)
 *             phi_P  = atan2(-P_4z, P_4x)
 *             alpha_LH = phi_SO + phi_P + pi/2     (EDD "0.5" literal
 *                                                   in pi-rad units)
 * Eq. 5.5.13: SPITCH = sin α_LH  →  row.chi_Y_deg = α_LH
 *             SYAW   = sin χ_z4  →  row.chi_Z_deg = χ_z4
 *             ROLLA  = θ'_x       →  row.chi_X_deg = θ'_x
 */
static void reconstruct_tlr_row(const double theta_rad[3],
                                const double X_S[3],
                                double MS4[3][3],
                                lvdc_orbital_timeline_row_t *row) {
    const double ty = theta_rad[1];
    const double tz = theta_rad[2];
    const double cy = cos(ty), sy = sin(ty);
    const double cz = cos(tz), sz = sin(tz);

    double P_S[3];
    P_S[0] =  cy * cz;
    P_S[1] =  sz;
    P_S[2] = -sy * cz;

    double P_4[3];
    lvdc_igm_matvec3(MS4, P_S, P_4);

    double R_4[3];
    lvdc_igm_matvec3(MS4, X_S, R_4);

    /* Eq. 5.5.11 — out-of-plane angle. Clamp sin argument so a
     * near-degenerate attitude does not produce a NaN. */
    double s_chi_z4 = P_4[1];
    if (s_chi_z4 >  1.0) s_chi_z4 =  1.0;
    if (s_chi_z4 < -1.0) s_chi_z4 = -1.0;
    const double chi_z4_rad = asin(s_chi_z4);

    /* Eq. 5.5.12. */
    const double phi_SO = atan2(R_4[2], R_4[0]);
    const double phi_P  = atan2(-P_4[2], P_4[0]);
    const double alpha_LH_rad = phi_SO + phi_P + (M_PI / 2.0);

    row->t_rel_sec = 0.0;
    row->mode      = LVDC_ORB_MODE_TRACK_LOCAL_REF;
    row->chi_X_deg = rad2deg(theta_rad[0]);
    row->chi_Y_deg = rad2deg(alpha_LH_rad);
    row->chi_Z_deg = rad2deg(chi_z4_rad);
    row->active    = 1;
}

void lvdc_sc_control_reset(lvdc_sc_control_state_t *s) {
    if (s == NULL) return;
    memset(s, 0, sizeof(*s));
    s->post_release_mode = LVDC_SC_PR_NONE;
}

void lvdc_sc_control_step(lvdc_sc_control_state_t *s,
                          bool DI9,
                          const double chi_cmd_rad[3],
                          const double theta_rad[3],
                          const double X_S[3],
                          double MS4[3][3],
                          const lvdc_orbital_timeline_row_t *nominal_row,
                          bool row_advance_edge,
                          lvdc_sc_control_outputs_t *out) {
    if (out != NULL) memset(out, 0, sizeof(*out));
    if (s == NULL) return;

    /* 1. DI9 rising edge — snapshot and latch (§5.5.5). */
    if (DI9 && !s->prev_DI9) {
        if (chi_cmd_rad != NULL) {
            s->chi_frozen_rad[0] = chi_cmd_rad[0];
            s->chi_frozen_rad[1] = chi_cmd_rad[1];
            s->chi_frozen_rad[2] = chi_cmd_rad[2];
        }
        s->sc_control_active = true;
        s->post_release_mode = LVDC_SC_PR_NONE;
    }

    /* 2. DI9 falling edge — pick post-release mode (§5.5.5.1/.2). */
    if (!DI9 && s->prev_DI9) {
        s->sc_control_active = false;
        const lvdc_orbital_mode_t m =
            (nominal_row != NULL) ? nominal_row->mode
                                   : LVDC_ORB_MODE_CHI_FREEZE;
        if (is_inertial_type(m)) {
            /* §5.5.5.1 Eq. 5.5.7 — hold at released gimbal angles. */
            if (theta_rad != NULL) {
                s->chi_hold_rad[0] = theta_rad[0];
                s->chi_hold_rad[1] = theta_rad[1];
                s->chi_hold_rad[2] = theta_rad[2];
            }
            s->post_release_mode = LVDC_SC_PR_INERTIAL_HOLD;
        } else if (m == LVDC_ORB_MODE_TRACK_LOCAL_REF
                   && theta_rad != NULL && X_S != NULL
                   && MS4 != NULL) {
            /* §5.5.5.2 Eqs. 5.5.8-5.5.13 — reconstruct TLR preset. */
            reconstruct_tlr_row(theta_rad, X_S, MS4,
                                &s->effective_row);
            s->post_release_mode = LVDC_SC_PR_TRACK_LOCAL_REF;
        } else {
            s->post_release_mode = LVDC_SC_PR_NONE;
        }
    }

    /* 3. Clear post-release state when the programmed timeline
     *    advances to the next row. */
    if (row_advance_edge) {
        s->post_release_mode = LVDC_SC_PR_NONE;
    }

    s->prev_DI9 = DI9;

    if (out == NULL) return;

    /* Build outputs. */
    out->sc_control_active = s->sc_control_active;
    out->mc27_grf          = s->grf_latched;
    out->out_D04           = s->grf_latched;
    out->out_D06           = s->grf_latched;

    if (s->sc_control_active) {
        out->override_chi    = true;
        out->chi_out_rad[0]  = s->chi_frozen_rad[0];
        out->chi_out_rad[1]  = s->chi_frozen_rad[1];
        out->chi_out_rad[2]  = s->chi_frozen_rad[2];
        return;
    }

    switch (s->post_release_mode) {
    case LVDC_SC_PR_INERTIAL_HOLD:
        out->mc27_bit17_inertial_after_sc = true;
        out->override_chi   = true;
        out->chi_out_rad[0] = s->chi_hold_rad[0];
        out->chi_out_rad[1] = s->chi_hold_rad[1];
        out->chi_out_rad[2] = s->chi_hold_rad[2];
        break;
    case LVDC_SC_PR_TRACK_LOCAL_REF:
        out->mc27_bit16_tlr_after_sc = true;
        if (X_S != NULL && MS4 != NULL) {
            double chi[3];
            lvdc_orbital_track_local_ref(X_S, MS4,
                                         &s->effective_row, chi);
            out->override_chi   = true;
            out->chi_out_rad[0] = chi[0];
            out->chi_out_rad[1] = chi[1];
            out->chi_out_rad[2] = chi[2];
        }
        break;
    case LVDC_SC_PR_NONE:
    default:
        break;
    }
}
