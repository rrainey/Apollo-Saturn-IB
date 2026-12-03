/*
 * test_orbital_scheduler_smoke.c — EDD §5.2 cadence boundaries.
 *
 * Walks the scheduler from pre-TB4 to T4 + 30 s with dt = 0.01 s
 * (the batch_sim dispatcher tick). Verifies:
 *   - No passes fire before T4 >= BN_5.
 *   - On the first in-mode step, all four passes fire together.
 *   - Thereafter guidance_1hz fires once per second (relative to
 *     T4 + BN_5), gimbal_read_4s every 4 s, nav_8s and telem_8s
 *     every 8 s.
 *   - NULL guards are harmless.
 */

#include "../lvdc_orbital_scheduler.h"

#include <stdio.h>
#include <stdbool.h>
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
    lvdc_orbital_scheduler_state_t s;
    lvdc_orbital_scheduler_reset(&s);

    const double BN_5 = 15.0;
    const double dt   = 0.01;

    lvdc_orbital_passes_t p;

    /* Pre-TB4: t4_sec = 0, no passes. */
    lvdc_orbital_scheduler_step(&s, 0.0, BN_5, &p);
    CHECK(!p.guidance_1hz && !p.gimbal_read_4s
          && !p.nav_8s && !p.telem_8s,
          "pre-TB4: no passes");
    CHECK(!s.orbital_mode_active, "mode inactive pre-TB4");

    /* TB4 active but still before BN_5: still no passes. */
    lvdc_orbital_scheduler_step(&s, 10.0, BN_5, &p);
    CHECK(!p.guidance_1hz && !p.gimbal_read_4s
          && !p.nav_8s && !p.telem_8s,
          "T4=10 < BN_5: no passes");
    CHECK(!s.orbital_mode_active, "mode inactive before BN_5");

    /* First tick at or above BN_5: fire everything. */
    lvdc_orbital_scheduler_step(&s, 15.0, BN_5, &p);
    CHECK(s.orbital_mode_active, "mode latched at T4 = BN_5");
    CHECK(p.guidance_1hz && p.gimbal_read_4s
          && p.nav_8s && p.telem_8s,
          "first in-mode step fires all passes");

    /* Walk 3000 integer ticks past the first in-mode step at dt =
     * 0.01, i.e. t_rel from 0.01 to 30.00 inclusive. Integer tick
     * counting avoids float accumulation drift in the test loop.
     * The first in-mode step already fired, so expect:
     *   guidance_1hz   : fires at t_rel = 1, 2, ..., 30     → 30
     *   gimbal_read_4s : fires at t_rel = 4, 8, ..., 28     → 7
     *   nav_8s/telem_8s: fires at t_rel = 8, 16, 24         → 3
     */
    int g1 = 0, g4 = 0, n8 = 0, t8 = 0;
    for (int tick = 1; tick <= 3000; tick++) {
        const double t4 = BN_5 + (double)tick * dt;
        lvdc_orbital_scheduler_step(&s, t4, BN_5, &p);
        if (p.guidance_1hz)   g1++;
        if (p.gimbal_read_4s) g4++;
        if (p.nav_8s)         n8++;
        if (p.telem_8s)       t8++;
    }
    CHECK(g1 == 30, "guidance_1hz fires 30 times in 30 s window");
    CHECK(g4 == 7,  "gimbal_read_4s fires 7 times in 30 s window");
    CHECK(n8 == 3,  "nav_8s fires 3 times in 30 s window");
    CHECK(t8 == 3,  "telem_8s fires 3 times in 30 s window");

    /* NULL guards. */
    lvdc_orbital_scheduler_reset(NULL);
    lvdc_orbital_scheduler_step(NULL, 0.0, 15.0, NULL);
    lvdc_orbital_scheduler_step(&s, 50.0, 15.0, NULL);

    if (g_fail == 0) {
        printf("test_orbital_scheduler_smoke: ALL CHECKS PASSED\n");
        return 0;
    }
    fprintf(stderr, "test_orbital_scheduler_smoke: %d FAIL(S)\n",
            g_fail);
    return 1;
}
