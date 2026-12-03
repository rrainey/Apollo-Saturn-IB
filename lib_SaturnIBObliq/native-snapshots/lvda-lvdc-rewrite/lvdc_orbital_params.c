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

    p.BN_5_sec = 15.0;

    /* Row 0: χ-Freeze at T4+0 (coast begin).
     * Chi values captured at mode entry by the guidance layer
     * (§5.5.1), so preset angles stay zero here. */
    p.timeline[0].t_rel_sec = 0.0;
    p.timeline[0].mode      = LVDC_ORB_MODE_CHI_FREEZE;
    p.timeline[0].active    = 1;

    /* Row 1: Track Local Reference at T4+20 s per TMX Table 2A.
     * Roll preset = pad_roll_L_deg (100°) so the CSM "Position I"
     * face stays down. Yaw out-of-plane preset = 0. */
    p.timeline[1].t_rel_sec = 20.0;
    p.timeline[1].mode      = LVDC_ORB_MODE_TRACK_LOCAL_REF;
    p.timeline[1].chi_X_deg = 100.0;   /* pad_roll_L_deg */
    p.timeline[1].chi_Y_deg = 0.0;     /* out-of-plane preset */
    p.timeline[1].chi_Z_deg = 0.0;
    p.timeline[1].active    = 1;

    /* Rows 2-4: unused on AS-205. */
    return p;
}
