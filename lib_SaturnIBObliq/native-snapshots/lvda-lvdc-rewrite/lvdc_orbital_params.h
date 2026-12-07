/*
 * lvdc_orbital_params.h — orbital-phase presets (EDD §5 + TM-X-62831).
 *
 * Phase A scope: carrier for the AS-205 orbital-mode preset values.
 * The EDD §5 code (nav, guidance, scheduler) reads from this struct
 * so mission-specific constants stay out of the algorithm modules.
 *
 * Preset data lands in Phase B. This header defines only the type
 * and the AS-205 factory. All fields are zero-initialised today;
 * the factory keeps the same values until Phase B cites each one.
 */

#ifndef LVDC_ORBITAL_PARAMS_H
#define LVDC_ORBITAL_PARAMS_H

#ifdef __cplusplus
extern "C" {
#endif

/* EDD §5.5 defines four orbital attitude modes. Part II holds up
 * to five preprogrammed timeline rows; AS-205 uses row 1 (χ-Freeze
 * at T4+0) and row 2 (Track Local Reference at T4+20 s). */
typedef enum {
    LVDC_ORB_MODE_CHI_FREEZE          = 0,  /* §5.5.1 */
    LVDC_ORB_MODE_INERTIAL_HOLD       = 1,  /* §5.5.2 */
    LVDC_ORB_MODE_TRACK_LOCAL_REF     = 2,  /* §5.5.3 */
    LVDC_ORB_MODE_INERTIAL_HOLD_OF_LR = 3   /* §5.5.4 */
} lvdc_orbital_mode_t;

/* One row of the Orbital Attitude Timeline (EDD §5.5, Part II). */
typedef struct {
    double              t_rel_sec;    /* Trigger time, T4-relative. */
    lvdc_orbital_mode_t mode;         /* Attitude mode at this slot. */
    double              chi_X_deg;    /* Roll preset (§5.5.6). */
    double              chi_Y_deg;    /* Pitch preset (inertial hold). */
    double              chi_Z_deg;    /* Yaw preset (inertial hold). */
    int                 active;       /* 0 = unused slot. */
} lvdc_orbital_timeline_row_t;

#define LVDC_ORBITAL_TIMELINE_ROWS 5

typedef struct {
    /* T4 + BN_5: boost-to-orbital mode switch (EDD §5.1, §5.3).
     * Boost nav continues from T4+0 through T4+BN_5 to capture the
     * S-IVB thrust tail-off. Orbital initialization fires at BN_5
     * (15.0 s per EDD Part II Table 1-1). */
    double BN_5_sec;

    /* Orbital attitude command rate limits (EDD Part II Table 1-1
     * at T4+0 and T4+BN_5):
     *   MSLIM1 = 0.6 deg/s roll
     *   MSLIM2 = 0.4 deg/s pitch and yaw */
    double chi_rate_limit_roll_degps;
    double chi_rate_limit_py_degps;

    /* Orbital minor-loop and DAC ladder timing/limits (EDD §5.2,
     * Part II Table 1-1 at T4+BN_5):
     *   minor loop drops from 25 Hz (40 ms) to 10 Hz (100 ms)
     *   MS25DT = 10 minor loops per 1 Hz MLS cycle
     *   MSK5   = 0.24 deg/minor (= 2.4 deg/s at 10 Hz) */
    double minor_loop_period_orb_sec;
    int    minors_per_mls_orb;
    double psi_rate_limit_orb_degps;

    /* Preprogrammed attitude timeline (EDD §5.5 + Part II). */
    lvdc_orbital_timeline_row_t timeline[LVDC_ORBITAL_TIMELINE_ROWS];
} lvdc_orbital_params_t;

/* Return AS-205 orbital presets. Phase A returns a zero-filled
 * struct with BN_5_sec = 0 and all timeline rows inactive — the
 * stubs do nothing with it today. */
lvdc_orbital_params_t lvdc_orbital_params_as205(void);

#ifdef __cplusplus
}
#endif

#endif /* LVDC_ORBITAL_PARAMS_H */
