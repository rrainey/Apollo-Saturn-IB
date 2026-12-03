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
        lvdc_orbital_guidance_step(&g, X_S, V_S, NULL, chi_out);
        CHECK(CLOSE(chi_out[0], chi_last[0]), "chi_X held");
        CHECK(CLOSE(chi_out[1], chi_last[1]), "chi_Y held");
        CHECK(CLOSE(chi_out[2], chi_last[2]), "chi_Z held");
    }

    /* Freeze without prior capture should emit zero and flag a
     * missing capture. */
    lvdc_orbital_guidance_state_t g2;
    lvdc_orbital_guidance_reset(&g2);
    double chi_out[3] = { 9, 9, 9 };
    lvdc_orbital_guidance_step(&g2, X_S, V_S, NULL, chi_out);
    CHECK(chi_out[0] == 0.0 && chi_out[1] == 0.0 && chi_out[2] == 0.0,
          "no-capture CHI_FREEZE emits zero");

    /* NULL guards. */
    lvdc_orbital_guidance_reset(NULL);
    lvdc_orbital_guidance_set_mode(NULL, LVDC_ORB_MODE_CHI_FREEZE,
                                   chi_last);
    lvdc_orbital_guidance_step(NULL, X_S, V_S, NULL, chi_out);

    if (g_fail == 0) {
        printf("test_orbital_guidance_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_orbital_guidance_smoke: %d FAIL(S)\n",
            g_fail);
    return 1;
}
