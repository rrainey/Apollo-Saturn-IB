/*
 * lvdc_orbital_params.c — AS-205 orbital-mode preset factory.
 *
 * BN_5 = 15.0 s is cited from EDD Part II Table 1-1 "Event Sequence
 * Timeline" (satinstunitibm_7.md lines 719-727), source code D3.
 * See memory/reference_bn5_value.md.
 *
 * Timeline rows follow TM-X-62831 Table 2A for AS-205:
 *   Row 0 at T4 + 0.0   — χ-Freeze, hold cutoff attitude (§5.5.1).
 *   Row 1 at T4 + 20.0  — Track Local Reference, CSM forward along
 *                         the velocity vector (§5.5.3).
 * Later rows (venting, safing, manual control) are deferred.
 */

#include "lvdc_orbital_params.h"

#include <string.h>

lvdc_orbital_params_t lvdc_orbital_params_as205(void) {
    lvdc_orbital_params_t p;
    memset(&p, 0, sizeof(p));

    p.BN_5_sec                  = 15.0;
    p.chi_rate_limit_roll_degps = 0.6;   /* MSLIM1, Part II Table 1-1 */
    p.chi_rate_limit_py_degps   = 0.4;   /* MSLIM2, Part II Table 1-1 */
    p.minor_loop_period_orb_sec = 0.1;   /* 10 Hz, §5.2 & Table 1-1 */
    p.minors_per_mls_orb        = 10;    /* MS25DT, 1 Hz MLS / 10 Hz ML */
    p.psi_rate_limit_orb_degps  = 2.4;   /* MSK5 = 0.24 deg/minor @ 10 Hz */

    /* Row 0: χ-Freeze at T4+0 (coast begin).
     * Chi values captured at mode entry by the guidance layer
     * (§5.5.1), so preset angles stay zero here. */
    p.timeline[0].t_rel_sec = 0.0;
    p.timeline[0].mode      = LVDC_ORB_MODE_CHI_FREEZE;
    p.timeline[0].active    = 1;

    /* Row 1: Track Local Reference at T4+20 s per TMX Table 2A and
     * EDD Part II Table 1-2 / Table 1-3 (ORBITAL GUIDANCE):
     *   SP_M2 = 0.0, CP_M2 = 1.0  -> alpha_IP = 0.0 deg (posigrade LH)
     *   SY_M2 = 0.0, CY_M2 = 1.0  -> chi_z4   = 0.0 deg (in-plane)
     *   RA_M2 = 0.0 deg           -> ROLLA    = 0.0 deg (Position I down)
     * The ST-124M S-frame +Z_S is already aligned to launch flight
     * azimuth (72 deg) and the ascent roll program already rolled
     * chi_x from -28 deg to 0 deg, so chi_x = 0 deg keeps Position I
     * facing down toward Earth. */
    p.timeline[1].t_rel_sec = 20.0;
    p.timeline[1].mode      = LVDC_ORB_MODE_TRACK_LOCAL_REF;
    p.timeline[1].chi_X_deg = 0.0;     /* RA_M2: Position I down */
    p.timeline[1].chi_Y_deg = 0.0;     /* alpha_IP: in-plane angle from LH */
    p.timeline[1].chi_Z_deg = 0.0;     /* chi_z4: out-of-plane angle */
    p.timeline[1].active    = 1;

    /* Rows 2-4: unused on AS-205. */
    return p;
}
