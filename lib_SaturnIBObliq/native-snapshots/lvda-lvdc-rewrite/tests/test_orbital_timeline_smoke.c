/*
 * test_orbital_timeline_smoke.c — Orbital Attitude Timeline
 * walker (EDD §5.5 + TM-X-62831 Table 2A).
 *
 * Verifies the AS-205 preset layout (row 0 at T4+0 χ-Freeze, row 1
 * at T4+20 Track Local Reference) and the walker's advance edges.
 */

#include "../lvdc_orbital_params.h"
#include "../lvdc_orbital_timeline.h"

#include <stdio.h>
#include <string.h>

static int g_fail = 0;

#define CHECK(cond, label) do {                                       \
    if (!(cond)) {                                                    \
        fprintf(stderr, "FAIL [%s] %s:%d  !(%s)\n",                   \
                (label), __FILE__, __LINE__, #cond);                  \
        g_fail++;                                                     \
    }                                                                 \
} while (0)

int main(void) {
    const lvdc_orbital_params_t params = lvdc_orbital_params_as205();

    /* Preset layout (EDD Part II Table 1-1, 1-2, 1-3). */
    CHECK(params.BN_5_sec == 15.0, "BN_5 = 15.0 sec");
    CHECK(params.chi_rate_limit_roll_degps == 0.6, "MSLIM1 = 0.6 deg/s");
    CHECK(params.chi_rate_limit_py_degps == 0.4, "MSLIM2 = 0.4 deg/s");
    CHECK(params.minor_loop_period_orb_sec == 0.1, "10 Hz orbital minor loop");
    CHECK(params.minors_per_mls_orb == 10, "MS25DT = 10 minors/MLS");
    CHECK(params.psi_rate_limit_orb_degps == 2.4, "MSK5 = 2.4 deg/s");
    CHECK(params.timeline[0].active, "row 0 active");
    CHECK(params.timeline[0].t_rel_sec == 0.0, "row 0 at T4+0");
    CHECK(params.timeline[0].mode == LVDC_ORB_MODE_CHI_FREEZE,
          "row 0 mode = CHI_FREEZE");
    CHECK(params.timeline[1].active, "row 1 active");
    CHECK(params.timeline[1].t_rel_sec == 20.0, "row 1 at T4+20");
    CHECK(params.timeline[1].mode == LVDC_ORB_MODE_TRACK_LOCAL_REF,
          "row 1 mode = TRACK_LOCAL_REF");
    CHECK(params.timeline[1].chi_X_deg == 0.0,
          "row 1 RA_M2 = 0.0 deg (Position I down)");
    CHECK(params.timeline[1].chi_Y_deg == 0.0,
          "row 1 alpha_IP = 0.0 deg (posigrade LH)");
    CHECK(params.timeline[1].chi_Z_deg == 0.0,
          "row 1 chi_z4 = 0.0 deg (in-plane)");
    CHECK(!params.timeline[2].active, "row 2 unused on AS-205");

    /* Walker. */
    lvdc_orbital_timeline_state_t s;
    lvdc_orbital_timeline_reset(&s);

    const lvdc_orbital_timeline_row_t *row = (void *)0x1;  /* sentinel */

    /* Pre-TB4 (callers gate on TB4; still safe to call with t4=0
     * before anything advances). With t4_sec = 0 and row 0 at
     * t_rel = 0, row 0 should fire. */
    lvdc_orbital_timeline_step(&s, 0.0, &params, &row);
    CHECK(row != NULL, "row 0 fires at T4 = 0");
    CHECK(row == &params.timeline[0], "walker returns row 0");
    CHECK(s.mode_changed, "mode_changed edge on row 0 fire");
    CHECK(s.current_row == 0, "current_row = 0");

    /* T4 = 10 s: still on row 0; no edge. */
    lvdc_orbital_timeline_step(&s, 10.0, &params, &row);
    CHECK(row == &params.timeline[0], "still on row 0 at T4=10");
    CHECK(!s.mode_changed, "no edge between rows");

    /* T4 = 20 s: row 1 fires on this tick. */
    lvdc_orbital_timeline_step(&s, 20.0, &params, &row);
    CHECK(row == &params.timeline[1], "row 1 fires at T4 = 20");
    CHECK(s.mode_changed, "mode_changed edge on row 1 fire");
    CHECK(s.current_row == 1, "current_row = 1");

    /* T4 = 100 s: no further rows, still row 1, no edge. */
    lvdc_orbital_timeline_step(&s, 100.0, &params, &row);
    CHECK(row == &params.timeline[1], "stays on row 1 past 20 s");
    CHECK(!s.mode_changed, "no edge past last row");

    /* Catch-up: fresh walker jumped straight to T4 = 50 — should
     * end on row 1 (the latest row whose trigger has been met). */
    lvdc_orbital_timeline_state_t s2;
    lvdc_orbital_timeline_reset(&s2);
    lvdc_orbital_timeline_step(&s2, 50.0, &params, &row);
    CHECK(row == &params.timeline[1], "catch-up lands on row 1");
    CHECK(s2.current_row == 1, "catch-up walks past row 0");

    /* NULL guards. */
    lvdc_orbital_timeline_reset(NULL);
    lvdc_orbital_timeline_step(NULL, 0.0, &params, NULL);
    lvdc_orbital_timeline_step(&s, 0.0, NULL, NULL);

    if (g_fail == 0) {
        printf("test_orbital_timeline_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_orbital_timeline_smoke: %d FAIL(S)\n",
            g_fail);
    return 1;
}
