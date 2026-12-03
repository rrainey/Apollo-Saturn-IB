/*
 * lvdc_orbital_guidance.h — orbital-phase guidance (EDD §5.5).
 *
 * The orbital guidance builds inertial platform gimbal commands
 * (χ_X, χ_Y, χ_Z) once per second (§5.2) according to the active
 * attitude mode:
 *
 *   §5.5.1  χ Freeze                    — hold gimbal angles at mode entry.
 *   §5.5.2  Inertial Attitude Hold      — command preset χ_X/Y/Z.
 *   §5.5.3  Track Local Reference       — Eqs. 5.5.2-5.5.6 + 4.4.85-87.
 *   §5.5.4  Inertial Hold of Local Ref  — freeze the §5.5.3 result.
 *
 * Phase A: state struct + a single step signature. Phase C
 * implements §5.5.1 and §5.5.3; §5.5.2 and §5.5.4 follow.
 */

#ifndef LVDC_ORBITAL_GUIDANCE_H
#define LVDC_ORBITAL_GUIDANCE_H

#include "lvdc_orbital_params.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    lvdc_orbital_mode_t mode;       /* Current attitude mode. */
    double chi_rad[3];              /* [0]=X, [1]=Y, [2]=Z, EDD §5.5. */
    double chi_frozen_rad[3];       /* Snapshot taken at Freeze entry. */
    int    frozen;                  /* 1 once chi_frozen_rad is valid. */
} lvdc_orbital_guidance_state_t;

/* Reset orbital guidance. Called from LVDA_LVDC_init. */
void lvdc_orbital_guidance_reset(lvdc_orbital_guidance_state_t *s);

/* Switch mode and (for §5.5.1 / §5.5.4) capture the current χ
 * command as the hold target. Phase A: stub. */
void lvdc_orbital_guidance_set_mode(lvdc_orbital_guidance_state_t *s,
                                    lvdc_orbital_mode_t mode,
                                    const double chi_last_rad[3]);

/* Run one guidance pass (nominally 1 Hz per EDD §5.2).
 *
 *   X_S      : orbital nav position in plumbline frame, m.
 *   V_S      : orbital nav velocity in plumbline frame, m/s.
 *   MS4      : target-plane rotation (EDD Eq. 2.3.5). Built at
 *              IGM init; the dispatcher passes g_igm.MS4 which
 *              is valid once IGM has enabled. May be NULL only if
 *              the active mode does not need it (CHI_FREEZE,
 *              INERTIAL_HOLD).
 *   row      : current timeline row. For TRACK_LOCAL_REF the row
 *              fields are interpreted as:
 *                chi_X_deg : ROLLA, preset gimbal-X in plumbline.
 *                chi_Y_deg : alpha_IP, in-plane preset angle from
 *                            local horizontal (0 = pure LH).
 *                chi_Z_deg : out-of-plane preset (chi_z4 in deg).
 *   chi_out  : [0]=X, [1]=Y, [2]=Z gimbal command in radians.
 *
 * chi_Z (yaw) is clamped to ±45° per EDD §4.4.2.2 / §5.5.3.
 * SMCY and SMCZ are zero during orbital mode (§4.4.2.2 narrative;
 * Part II Table 1-1 sets SMC corrections to zero at T4+0).
 */
void lvdc_orbital_guidance_step(
        lvdc_orbital_guidance_state_t *s,
        const double X_S[3],
        const double V_S[3],
        double MS4[3][3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]);

/* EDD §5.5.3 Eqs. 5.5.2-5.5.6 + 4.4.85-87 — Track Local Reference
 * gimbal commands for a single pass. Exposed so §5.5.5.2 (TLR
 * After S/C Control, lvdc_sc_control) can run the same math with a
 * reconstructed row preset.
 *
 * Caller must provide a non-null row and MS4. chi_Z is clamped to
 * ±45° per §4.4.2.2. SMCY = SMCZ = 0 (orbital-mode convention). */
void lvdc_orbital_track_local_ref(
        const double X_S[3],
        double MS4[3][3],
        const lvdc_orbital_timeline_row_t *row,
        double chi_out_rad[3]);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_GUIDANCE_H */
