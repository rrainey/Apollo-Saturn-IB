/*
 * test_sc_control_smoke.c — EDD §5.5.5, §5.5.5.1, §5.5.5.2.
 *
 * Covers:
 *   - Idle: no override, no MC27 bits.
 *   - DI9 rising edge → snapshot and hold (§5.5.5, bit 12).
 *   - DI9 falling edge during CHI_FREEZE → §5.5.5.1 inertial hold
 *     at released θ, bit 17.
 *   - DI9 falling edge during TRACK_LOCAL_REF → §5.5.5.2 TLR-
 *     after-SC with reconstructed α_LH, bit 16.
 *   - row_advance_edge clears post-release state and bits.
 */

#include "../lvdc_orbital_params.h"
#include "../lvdc_sc_control.h"

#include <math.h>
#include <stdio.h>

static int g_fail = 0;

#define CHECK(cond, label) do {                                       \
    if (!(cond)) {                                                    \
        fprintf(stderr, "FAIL [%s] %s:%d  !(%s)\n",                   \
                (label), __FILE__, __LINE__, #cond);                  \
        g_fail++;                                                     \
    }                                                                 \
} while (0)

#define CLOSE(a, b) (fabs((a) - (b)) < 1e-9)

int main(void) {
    lvdc_sc_control_state_t s;
    lvdc_sc_control_reset(&s);

    lvdc_sc_control_outputs_t out;

    const double chi_a[3]  = { 1.0, -1.0, 0.1 };
    const double chi_b[3]  = { 2.0, -2.0, 0.2 };
    const double theta_a[3] = { 1.745, -1.04, 0.012 };   /* radians */
    const double X_S[3]    = { 6.6e6, 0.0, 0.0 };
    double MS4_I[3][3] = {{1,0,0},{0,1,0},{0,0,1}};
    const lvdc_orbital_timeline_row_t row_freeze = {
        .mode = LVDC_ORB_MODE_CHI_FREEZE, .active = 1
    };
    const lvdc_orbital_timeline_row_t row_tlr = {
        .mode = LVDC_ORB_MODE_TRACK_LOCAL_REF,
        .chi_X_deg = 100.0, .chi_Y_deg = 0.0, .chi_Z_deg = 0.0,
        .active = 1
    };

    /* Idle. */
    lvdc_sc_control_step(&s, false, chi_a, theta_a, X_S, MS4_I,
                         &row_freeze, false, &out);
    CHECK(!out.override_chi,    "idle: no override");
    CHECK(!out.sc_control_active, "idle: bit 12 clear");
    CHECK(!out.mc27_bit16_tlr_after_sc, "idle: bit 16 clear");
    CHECK(!out.mc27_bit17_inertial_after_sc, "idle: bit 17 clear");

    /* Rising edge — snapshot chi_a. */
    lvdc_sc_control_step(&s, true, chi_a, theta_a, X_S, MS4_I,
                         &row_freeze, false, &out);
    CHECK(out.override_chi && out.sc_control_active,
          "rising: override + bit 12");
    CHECK(CLOSE(out.chi_out_rad[0], chi_a[0]), "snapshot X");

    /* Hold: input chi_b ignored. */
    lvdc_sc_control_step(&s, true, chi_b, theta_a, X_S, MS4_I,
                         &row_freeze, false, &out);
    CHECK(CLOSE(out.chi_out_rad[0], chi_a[0]), "hold: snapshot X");

    /* --- §5.5.5.1 Inertial Hold After S/C Control ---
     * Falling edge while nominal row is CHI_FREEZE. */
    lvdc_sc_control_step(&s, false, chi_b, theta_a, X_S, MS4_I,
                         &row_freeze, false, &out);
    CHECK(!out.sc_control_active, "falling: bit 12 clear");
    CHECK(out.mc27_bit17_inertial_after_sc, "§5.5.5.1: bit 17 set");
    CHECK(!out.mc27_bit16_tlr_after_sc, "§5.5.5.1: bit 16 clear");
    CHECK(out.override_chi, "§5.5.5.1: override active");
    CHECK(CLOSE(out.chi_out_rad[0], theta_a[0]),
          "§5.5.5.1: hold θ_x");
    CHECK(CLOSE(out.chi_out_rad[1], theta_a[1]),
          "§5.5.5.1: hold θ_y");
    CHECK(CLOSE(out.chi_out_rad[2], theta_a[2]),
          "§5.5.5.1: hold θ_z");

    /* Row advance clears the post-release state. */
    lvdc_sc_control_step(&s, false, chi_b, theta_a, X_S, MS4_I,
                         &row_freeze, true, &out);
    CHECK(!out.mc27_bit17_inertial_after_sc,
          "row advance: bit 17 cleared");
    CHECK(!out.override_chi, "row advance: no override");

    /* --- §5.5.5.2 Track Local Reference After S/C Control ---
     * Reset, rising edge, falling edge while nominal row is TLR. */
    lvdc_sc_control_reset(&s);
    lvdc_sc_control_step(&s, true, chi_a, theta_a, X_S, MS4_I,
                         &row_tlr, false, &out);
    CHECK(out.sc_control_active, "TLR: DI9 rising latched");

    lvdc_sc_control_step(&s, false, chi_a, theta_a, X_S, MS4_I,
                         &row_tlr, false, &out);
    CHECK(!out.sc_control_active, "TLR: falling cleared bit 12");
    CHECK(out.mc27_bit16_tlr_after_sc, "§5.5.5.2: bit 16 set");
    CHECK(!out.mc27_bit17_inertial_after_sc,
          "§5.5.5.2: bit 17 clear");
    CHECK(out.override_chi, "§5.5.5.2: override active");
    /* Output should be finite (§5.5.3 math with reconstructed row). */
    CHECK(isfinite(out.chi_out_rad[0]), "§5.5.5.2: chi_X finite");
    CHECK(isfinite(out.chi_out_rad[1]), "§5.5.5.2: chi_Y finite");
    CHECK(isfinite(out.chi_out_rad[2]), "§5.5.5.2: chi_Z finite");
    /* Roll preserved as released θ_x per Eq. 5.5.8. */
    CHECK(CLOSE(out.chi_out_rad[0], theta_a[0]),
          "§5.5.5.2: ROLLA = θ_x");

    /* NULL guards. */
    lvdc_sc_control_reset(NULL);
    lvdc_sc_control_step(NULL, true, chi_a, theta_a, X_S, MS4_I,
                         &row_tlr, false, &out);
    lvdc_sc_control_step(&s, true, NULL, NULL, NULL, NULL,
                         NULL, false, &out);
    lvdc_sc_control_step(&s, true, chi_a, theta_a, X_S, MS4_I,
                         &row_tlr, false, NULL);

    if (g_fail == 0) {
        printf("test_sc_control_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_sc_control_smoke: %d FAIL(S)\n", g_fail);
    return 1;
}
