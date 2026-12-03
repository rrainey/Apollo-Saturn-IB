/*
 * test_sc_control_smoke.c — EDD §5.5.5 S/C Control state machine.
 *
 * Walks the DI9 state machine through:
 *   - Pre-flight idle (DI9 = 0): no override, MC27 bit 12 clear.
 *   - Rising DI9 edge: snapshot captured, override_chi set, bit 12 set.
 *   - Hold while DI9 = 1: snapshot held even if the input chi changes.
 *   - Falling edge: override clears; dispatcher resumes orbital guid.
 *   - Second rising edge captures a fresh snapshot.
 *   - NULL guards are harmless.
 */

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

#define CLOSE(a, b) (fabs((a) - (b)) < 1e-12)

int main(void) {
    lvdc_sc_control_state_t s;
    lvdc_sc_control_reset(&s);

    lvdc_sc_control_outputs_t out;

    const double chi_a[3] = { 1.0, -1.0, 0.1 };
    const double chi_b[3] = { 2.0, -2.0, 0.2 };
    const double chi_c[3] = { 3.0, -3.0, 0.3 };

    /* Pre-flight: DI9 = 0, no override. */
    lvdc_sc_control_step(&s, false, chi_a, &out);
    CHECK(!out.override_chi,       "idle: no override");
    CHECK(!out.sc_control_active,  "idle: bit 12 clear");
    CHECK(!out.mc27_grf,           "idle: GRF clear");

    /* Rising edge — snapshot chi_a, latch active. */
    lvdc_sc_control_step(&s, true, chi_a, &out);
    CHECK(out.override_chi,        "rising: override set");
    CHECK(out.sc_control_active,   "rising: bit 12 set");
    CHECK(CLOSE(out.chi_out_rad[0], chi_a[0]), "snapshot X");
    CHECK(CLOSE(out.chi_out_rad[1], chi_a[1]), "snapshot Y");
    CHECK(CLOSE(out.chi_out_rad[2], chi_a[2]), "snapshot Z");

    /* While active, input chi_b ignored — snapshot held. */
    for (int i = 0; i < 5; i++) {
        lvdc_sc_control_step(&s, true, chi_b, &out);
        CHECK(out.override_chi, "hold: override still set");
        CHECK(CLOSE(out.chi_out_rad[0], chi_a[0]), "hold: X");
        CHECK(CLOSE(out.chi_out_rad[1], chi_a[1]), "hold: Y");
        CHECK(CLOSE(out.chi_out_rad[2], chi_a[2]), "hold: Z");
    }

    /* Falling edge — release. */
    lvdc_sc_control_step(&s, false, chi_b, &out);
    CHECK(!out.override_chi,       "falling: override cleared");
    CHECK(!out.sc_control_active,  "falling: bit 12 cleared");

    /* Second rising edge captures a fresh snapshot (chi_c). */
    lvdc_sc_control_step(&s, true, chi_c, &out);
    CHECK(out.override_chi,  "2nd rising: override set");
    CHECK(CLOSE(out.chi_out_rad[0], chi_c[0]), "2nd snapshot X");
    CHECK(CLOSE(out.chi_out_rad[1], chi_c[1]), "2nd snapshot Y");
    CHECK(CLOSE(out.chi_out_rad[2], chi_c[2]), "2nd snapshot Z");

    /* NULL guards. */
    lvdc_sc_control_reset(NULL);
    lvdc_sc_control_step(NULL, true, chi_a, &out);
    lvdc_sc_control_step(&s, true, NULL, &out);   /* no crash */
    lvdc_sc_control_step(&s, true, chi_a, NULL);

    if (g_fail == 0) {
        printf("test_sc_control_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_sc_control_smoke: %d FAIL(S)\n", g_fail);
    return 1;
}
