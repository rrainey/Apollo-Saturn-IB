/*
 * test_orbital_guidance_smoke.c — EDD §5.5.1 χ Freeze.
 *
 * Verifies that set_mode captures the last gimbal command and
 * step emits it unchanged on subsequent calls, matching the
 * Part II Table 1-1 "Start a χ freeze. Maintain constant χ
 * commands" rule at T4+0.
 */

#include "../lvdc_orbital_guidance.h"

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

#define CLOSE(a, b) (fabs((a) - (b)) < 1e-12)

int main(void) {
    lvdc_orbital_guidance_state_t g;
    lvdc_orbital_guidance_reset(&g);

    const double X_S[3] = { 6.6e6, 0.0, 0.0 };
    const double V_S[3] = { 0.0, 0.0, 7780.0 };

    /* Capture a representative cutoff chi: roll = pad_roll_L_deg
     * in radians, pitch ≈ -1.04 rad, yaw small. */
    const double chi_last[3] = { 1.745329, -1.04, 0.012 };
    lvdc_orbital_guidance_set_mode(&g,
                                   LVDC_ORB_MODE_CHI_FREEZE,
                                   chi_last);
    CHECK(g.frozen, "frozen flag set on CHI_FREEZE entry");

    /* Walk ten steps; output must equal the captured chi each time. */
    for (int i = 0; i < 10; i++) {
        double chi_out[3] = { 0.0, 0.0, 0.0 };
        lvdc_orbital_guidance_step(&g, X_S, V_S, NULL, NULL, chi_out);
        CHECK(CLOSE(chi_out[0], chi_last[0]), "chi_X held");
        CHECK(CLOSE(chi_out[1], chi_last[1]), "chi_Y held");
        CHECK(CLOSE(chi_out[2], chi_last[2]), "chi_Z held");
    }

    /* Freeze without prior capture should emit zero and flag a
     * missing capture. */
    lvdc_orbital_guidance_state_t g2;
    lvdc_orbital_guidance_reset(&g2);
    double chi_out[3] = { 9, 9, 9 };
    lvdc_orbital_guidance_step(&g2, X_S, V_S, NULL, NULL, chi_out);
    CHECK(chi_out[0] == 0.0 && chi_out[1] == 0.0 && chi_out[2] == 0.0,
          "no-capture CHI_FREEZE emits zero");

    /* §5.5.3 Track Local Reference — alpha_IP = 0 (pure local
     * horizontal, CSM forward along velocity). The vehicle is at
     * TMX Table 4 cutoff conditions; MS4 is the identity for this
     * test so R_4 = X_S. Expected chi_y ≈ -phi_i (range angle),
     * chi_z ≈ 0, chi_x = ROLLA preset.
     *
     * With MS4 = I and X_S = (6.6e6, 0, 0):
     *   R_4 = (6.6e6, 0, 0)
     *   R_4_tp = 6.6e6
     *   -X_4/R = -1, -Z_4/R = 0
     *   SPITCH=0, CPITCH=1
     *   sin(chi_y4) = -1
     *   cos(chi_y4) =  0
     *   chi_y4 = -pi/2
     *   thrust_4 = (0, 0, 1); thrust_S = (0, 0, 1) via MS4^T = I
     *   chi_y = atan2(-1, 0) = -pi/2   (per Eq. 4.4.86)
     *   chi_z = asin(0) = 0            (per Eq. 4.4.87)
     *   chi_x = ROLLA = 100° in radians
     */
    lvdc_orbital_guidance_state_t g3;
    lvdc_orbital_guidance_reset(&g3);
    g3.mode = LVDC_ORB_MODE_TRACK_LOCAL_REF;

    double MS4_identity[3][3] = {
        { 1.0, 0.0, 0.0 },
        { 0.0, 1.0, 0.0 },
        { 0.0, 0.0, 1.0 }
    };
    const double X_S_cutoff[3] = { 6.6e6, 0.0, 0.0 };
    lvdc_orbital_timeline_row_t row_track = {
        .t_rel_sec = 20.0,
        .mode      = LVDC_ORB_MODE_TRACK_LOCAL_REF,
        .chi_X_deg = 100.0,
        .chi_Y_deg = 0.0,
        .chi_Z_deg = 0.0,
        .active    = 1,
    };

    double chi_tlr[3] = { 0.0, 0.0, 0.0 };
    lvdc_orbital_guidance_step(&g3, X_S_cutoff, V_S, MS4_identity,
                               &row_track, chi_tlr);
    CHECK(CLOSE(chi_tlr[0], 100.0 * M_PI / 180.0),
          "TLR chi_X = ROLLA (100 deg)");
    CHECK(fabs(chi_tlr[1] - (-M_PI / 2.0)) < 1e-9,
          "TLR chi_Y ≈ -pi/2 at purely-X_4 position");
    CHECK(fabs(chi_tlr[2]) < 1e-9, "TLR chi_Z = 0");

    /* chi_Z clamp: pathological chi_Z preset > 45° should saturate. */
    lvdc_orbital_timeline_row_t row_clamp = row_track;
    row_clamp.chi_Z_deg = 60.0;
    lvdc_orbital_guidance_step(&g3, X_S_cutoff, V_S, MS4_identity,
                               &row_clamp, chi_tlr);
    CHECK(fabs(chi_tlr[2]) <= (M_PI / 4.0) + 1e-9,
          "TLR chi_Z clamped to +/-45 deg");

    /* NULL guards. */
    lvdc_orbital_guidance_reset(NULL);
    lvdc_orbital_guidance_set_mode(NULL, LVDC_ORB_MODE_CHI_FREEZE,
                                   chi_last);
    lvdc_orbital_guidance_step(NULL, X_S, V_S, NULL, NULL, chi_out);

    if (g_fail == 0) {
        printf("test_orbital_guidance_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_orbital_guidance_smoke: %d FAIL(S)\n",
            g_fail);
    return 1;
}
