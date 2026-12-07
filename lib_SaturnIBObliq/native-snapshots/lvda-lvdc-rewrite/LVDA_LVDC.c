/*
 * LVDA_LVDC.c — obliq-2 native atomic entry points for the LVDC
 * rewrite.
 *
 * Thin dispatcher. The real EDD-anchored work lives in the per-
 * section modules (lvdc_nav, lvdc_frames, lvdc_quant, and the Phase
 * C+ additions). This file owns only:
 *   - the public ABI contract (LVDA_LVDC_* entry points)
 *   - the mapping from obliq-2 inputs/outputs to the internal
 *     rewrite state
 *   - the per-step scheduling (per-tick guard + BML gate)
 *
 * See docs/LVDC_REWRITE_PLAN.md for scope and milestones.
 * See docs/LVDC_RK4_REENTRY_REPORT.md for the obliq-2 native
 * atomic scheduling contract.
 *
 * Phase B.4 scope: nav path (EDD §3.4, §4.2, §4.3) is wired. The
 * dispatcher publishes R_S_bar_m from the nav state and passes
 * Theta_deg through to the theta_deg output. Guidance outputs
 * (Psi_deg, stage-event discretes, T1_sec) remain zero until
 * Phase C lands lvdc_igm and Phase D lands lvdc_scheduler.
 */

#include "LVDA_LVDC.h"

#include "lvdc_chi_to_psi.h"
#include "lvdc_dac.h"
#include "lvdc_hsl.h"
#include "lvdc_igm.h"
#include "lvdc_internal.h"
#include "lvdc_minor_loop.h"
#include "lvdc_moverf.h"
#include "lvdc_nav.h"
#include "lvdc_orbital_guidance.h"
#include "lvdc_orbital_nav.h"
#include "lvdc_orbital_params.h"
#include "lvdc_orbital_scheduler.h"
#include "lvdc_orbital_timeline.h"
#include "lvdc_params.h"
#include "lvdc_preigm.h"
#include "lvdc_sc_control.h"
#include "lvdc_timebase.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Debug trace file. Enabled by setting env var
 * LVDC_IGM_DEBUG_CSV to a path. Written once per BML inside the
 * IGM update block. */
static FILE *g_igm_dbg_fp;

/* The rewrite keeps its own state in a module-local singleton. The
 * obliq-2 native atomic ABI stores sub-system state in the
 * LVDA_LVDC_t struct, but the rewrite does not use its codegen-shaped
 * signals_t / states_t layout. A file-scope static works because the
 * obliq-2 host does not instantiate LVDA_LVDC more than once in the
 * Saturn IB plant.
 *
 * Init resets this cleanly, so there is no cross-run state leak.
 * Per the RK4 report, statics survive across RK4 stages (good) and
 * across LVDC restarts (hence the explicit reset in init). */
static lvdc_state_t             g_lvdc;
static lvdc_params_t            g_params;
static lvdc_minor_loop_state_t  g_minor_loop;
static lvdc_dac_state_t         g_dac;

/* IGM state (Phase C.3f-2/5). `g_igm_enabled` latches true the
 * first BML on or after T1 >= params.igm_enable_from_T1_sec (a
 * coarse surrogate for T3+25 until Phase D wires up the time
 * bases). At the latch, presets are rebuilt from g_params and
 * the state is re-initialised so IGM starts from a clean slate.
 *
 * The IGM is driven once per BML inside the BML gate; the output
 * chi_y, chi_z are held in g_chi_igm_rad for the 25 Hz minor
 * loop to consume. `g_igm_valid` is set to true the first BML
 * IGM returns a non-error result; before that the dispatcher
 * passes through preigm commands to avoid commanding chi = 0. */
static lvdc_igm_state_t         g_igm;
static lvdc_igm_presets_t       g_igm_presets;
static lvdc_moverf_state_t      g_moverf;
static bool                     g_igm_enabled;
static bool                     g_igm_valid;
static double                   g_chi_igm_rad[2];  /* [0]=pitch, [1]=yaw */

/* Time-base + event-discrete state. Advanced every tick inside
 * compute_outputs; read by publish_outputs. */
static lvdc_timebase_state_t    g_timebase;

/* HSL state (EDD §4.4.2.4). Stepped each BML once IGM is enabled;
 * fires the cutoff edge into the time-base state machine. */
static lvdc_hsl_state_t         g_hsl;
static bool                     g_hsl_cutoff_edge_pending;

/* Orbital-mode state (EDD §5). Active once TB4 latches at S-IVB
 * cutoff. Scheduler (§5.2), timeline (§5.5), orbital nav (§5.3–5.4),
 * orbital guidance (§5.5), and S/C Control (§5.5.5) run here. */
static lvdc_orbital_params_t          g_orbital_params;
static lvdc_orbital_scheduler_state_t g_orbital_sched;
static lvdc_orbital_timeline_state_t  g_orbital_tl;
static lvdc_orbital_guidance_state_t  g_orbital_guid;
static lvdc_sc_control_state_t        g_sc_control;
static lvdc_orbital_nav_state_t       g_orbital_nav;
static double                         g_orbital_nav_t4_last_sec;
static double                         g_orbital_chi_rad[3];
static bool                           g_orbital_mls_pending;
static bool                           g_prev_sc_inertial_after;

/* Latch state for the GRR and liftoff edges.  Live outside g_lvdc because
 * g_lvdc.sensor.liftoff_latched is the "has it ever fired" flag; these
 * track the previous tick's input for rising-edge detection.
 *
 * GRR (Guidance Reference Release) is the nominal pad event that
 * zero-resets the PIPAs (EDD §4.2.3) and seeds X_0/V_0 (EDD §3.4).
 * The plant publishes bGRR at sim_t = T_L_prime_sec + GRR_offset_sec
 * (AS-205: 295 s per TM-X-62831).  The rewrite now latches on bGRR
 * rising edge; lvdc_nav_liftoff_latch seeds G_S_prev with gravity at
 * X_0 and records t_latch_sec so the first bml_step uses the actual
 * elapsed time rather than a nominal 1.6 s.  Together these keep the
 * 5 s pad-hold's V_m (+1g) and V_Sg (-1g) integrals cancelling clean,
 * so Eq. 4.3.5 stays at V_S_init through pad hold. */
static bool s_prev_bGRR;
static bool s_prev_bLiftoff;

/* ---------------------------------------------------------------------
 * Helpers
 * ------------------------------------------------------------------ */

/* Return the number of fundamental ticks between BML reads at the
 * host's dt. Guards against dt==0 at init. */
static unsigned long long bml_ticks_per_BML(double dt) {
    if (dt <= 0.0) return 0ULL;
    const double n = round(1.6 / dt);
    return (n > 0.0) ? (unsigned long long)n : 0ULL;
}

/* Return the number of fundamental ticks between minor loops.
 * EDD §8.1: 40 ms (25 Hz) during boost; §5.2 & Part II Table 1-1:
 * switches to 100 ms (10 Hz) at T4 + BN_5. */
static unsigned long long minor_loop_ticks_for_period(double dt,
                                                      double period_sec) {
    if (dt <= 0.0 || period_sec <= 0.0) return 0ULL;
    const double n = round(period_sec / dt);
    return (n > 0.0) ? (unsigned long long)n : 0ULL;
}

/* Convert a 3-vector from radians to degrees in place. */
static void rad_to_deg_vec(const double in_rad[3], double out_deg[3]) {
    const double k = 180.0 / M_PI;
    for (int i = 0; i < 3; i++) {
        out_deg[i] = in_rad[i] * k;
    }
}

/* Convert a 3-vector from degrees to radians. */
static void deg_to_rad_vec(const double in_deg[3], double out_rad[3]) {
    const double k = M_PI / 180.0;
    for (int i = 0; i < 3; i++) {
        out_rad[i] = in_deg[i] * k;
    }
}

/* Publish nav state and the attitude command to the obliq-2 ABI
 * outputs. Called every compute_outputs invocation (4× per major
 * step); safe to re-run because all state is held in module-local
 * singletons that only update once per tick. */
static void publish_outputs(LVDA_LVDC_t *model) {
    /* EDD §4.3.3 / §5.4: R_S_bar_m is the plumbline-frame position.
     * During boost it is updated on BML ticks inside lvdc_nav_bml_step;
     * once orbital navigation initializes at T4+BN_5 (§5.3) it publishes
     * the extrapolated orbital position R_OG (Eq. 5.4.1). */
    const double *R_pub = g_orbital_nav.initialized
        ? g_orbital_nav.R_OG
        : g_lvdc.nav.published_R_S_bar_m;
    for (int i = 0; i < 3; i++) {
        model->outputs.R_S_bar_m[i] = R_pub[i];
    }

    /* Pass-through of the ST-124M resolver readings. The parent FCC
     * reads this port; the current snapshot does the same memcpy at
     * the end of its compute. */
    memcpy(model->outputs.theta_deg,
           model->inputs.Theta_deg,
           sizeof(model->outputs.theta_deg));

    /* Attitude error command (EDD §8.2.3). g_dac.psi_rad holds the
     * last DAC output in radians; the obliq-2 boundary is in
     * degrees. */
    rad_to_deg_vec(g_dac.psi_rad, model->outputs.Psi_deg);

    /* T1_sec: elapsed time since liftoff, read for downstream
     * consumers. */
    model->outputs.T1_sec = g_lvdc.tb1.T1_sec;

    /* Stage-event discretes derived from the time-base state
     * machine (Phase D.1-D.2). See lvdc_timebase.h for the
     * thresholds. Refined post-cutoff behaviour arrives with
     * HSL (Eqs. 4.4.88-94) in Phase D.5. */
    lvdc_timebase_discretes_t disc;
    lvdc_timebase_discretes(&g_timebase, model->time, &disc);
    model->outputs.bSIVEngineStart     = disc.bSIVEngineStart;
    model->outputs.bSIVCutoff          = disc.bSIVCutoff;
    model->outputs.bIECO               = disc.bIECO;
    model->outputs.bOECO               = disc.bOECO;
    model->outputs.bSimulinkSIVBEnable = disc.bSimulinkSIVBEnable;
    model->outputs.bUllageMotorStart   = disc.bUllageMotorStart;
    model->outputs.bSIVBurn            = disc.bSIVBurn;
    model->outputs.bSIVCoast           = disc.bSIVCoast;
    model->outputs.bSwitchpoin5        = disc.bSwitchpoin5;
    model->outputs.bSIBStageSep        = disc.bSIBStageSep;
}

/* Run the attitude-command pipeline once. See lvdc_preigm,
 * lvdc_minor_loop, lvdc_chi_to_psi, and lvdc_dac for EDD section
 * references.
 *
 * The caller gates the invocation to the minor-loop rate (40 ms per
 * EDD §8.1 during boost). `dt_minor_sec` is the elapsed time since
 * the previous invocation, in seconds. */
static void step_attitude_pipeline(const LVDA_LVDC_t *model,
                                   double dt_minor_sec,
                                   bool fresh_mls,
                                   int minors_per_mls) {
    double chi_cmd_rad[3];
    double chi_prime_rad[3];
    double theta_prime_rad[3];
    double psi_body_rad[3];
    double psi_dac_rad[3];

    /* Pre-IGM time-tilt (EDD §4.4.1, TMX Appendix B).
     * Before liftoff, T1_sec is zero and lvdc_preigm_chi_cmd returns
     * the pad-hold values. */
    lvdc_preigm_chi_cmd(&g_params, g_lvdc.tb1.T1_sec, chi_cmd_rad);

    /* IGM takeover (EDD §4.4.2, Eqs. 4.4.86-87). Once g_igm_enabled
     * latches, the pitch (chi_y, index 1) and yaw (chi_z, index 2)
     * commands come from the BML-rate IGM compute held in
     * g_chi_igm_rad. Roll (chi_x, index 0) stays with preigm per
     * EDD §4.4.1 — IGM does not command roll. */
    if (g_igm_enabled && g_igm_valid) {
        chi_cmd_rad[1] = g_chi_igm_rad[0];  /* pitch */
        chi_cmd_rad[2] = g_chi_igm_rad[1];  /* yaw   */
    }

    /* Orbital takeover (EDD §5.5). Once the orbital timeline has
     * advanced (Row 0 fires at T4+0), guidance commands come from
     * g_orbital_chi_rad, which the per-tick-guard block in
     * compute_outputs updates before this pipeline runs. CHI_FREEZE
     * holds the pre-cutoff gimbal angles, so routing is bit-for-bit
     * no-op through T4+20 s; §5.5.3 Track Local Reference takes
     * over at Row 1. */
    if (g_orbital_guid.frozen) {
        chi_cmd_rad[0] = g_orbital_chi_rad[0];
        chi_cmd_rad[1] = g_orbital_chi_rad[1];
        chi_cmd_rad[2] = g_orbital_chi_rad[2];
    }

    /* Orbital rate/ladder limits (EDD Part II Table 1-1):
     *   - From T4+0 onward: MSLIM1 = 0.6 deg/s roll, MSLIM2 = 0.4 deg/s
     *     pitch and yaw.
     *   - From T4+BN_5 onward: MSK5 = 0.24 deg/minor (= 2.4 deg/s at
     *     10 Hz minor loop) on all DAC ladder channels.
     * Pre-TB4 uses g_params unmodified (bit-identical boost path). */
    lvdc_params_t p_eff = g_params;
    if (g_timebase.started[3]) {
        const double d2r = M_PI / 180.0;
        p_eff.chi_rate_limit_radps[0] =
            g_orbital_params.chi_rate_limit_roll_degps * d2r;
        p_eff.chi_rate_limit_radps[1] =
            g_orbital_params.chi_rate_limit_py_degps * d2r;
        p_eff.chi_rate_limit_radps[2] =
            g_orbital_params.chi_rate_limit_py_degps * d2r;
        if (g_orbital_sched.orbital_mode_active) {
            p_eff.psi_rate_limit_radps =
                g_orbital_params.psi_rate_limit_orb_degps * d2r;
        }
    }

    /* Minor-loop command update (EDD §8.3.1 Eq. 8.3.1). On the MLS
     * edge recompute Δχ' = (χ − χ') / N; apply Δχ' each minor loop. */
    lvdc_minor_loop_step(&g_minor_loop, &p_eff,
                         chi_cmd_rad, fresh_mls, minors_per_mls,
                         dt_minor_sec, chi_prime_rad);

    /* Gimbal-to-body transform (EDD §8.3.2 + Eq. 8.2.2). */
    deg_to_rad_vec(model->inputs.Theta_deg, theta_prime_rad);
    lvdc_chi_to_psi_transform(chi_prime_rad, theta_prime_rad,
                              psi_body_rad);

    /* Rate limit, saturate, quantize (EDD §8.2.3). */
    lvdc_dac_step(&g_dac, &p_eff, psi_body_rad, dt_minor_sec,
                  psi_dac_rad);

}

/* ---------------------------------------------------------------------
 * ABI entry points
 * ------------------------------------------------------------------ */

void LVDA_LVDC_init(LVDA_LVDC_t* model) {
    memset(model, 0, sizeof(*model));
    model->enabled = 1;

    lvdc_nav_reset(&g_lvdc);
    lvdc_minor_loop_reset(&g_minor_loop);
    lvdc_dac_reset(&g_dac);
    g_params = lvdc_params_as205();
    s_prev_bGRR = false;
    s_prev_bLiftoff = false;

    /* IGM: build presets from params and init with those. The
     * state is re-initialised at the IGM-enable latch so this
     * initial call is just for a well-defined struct. (M/F)
     * smoothing primes with (M/F)_0 and starts collecting the
     * instantaneous ring at the first BML after liftoff. */
    lvdc_igm_presets_from_params(&g_params, &g_igm_presets);
    lvdc_igm_init(&g_igm, &g_igm_presets);
    lvdc_moverf_prime(&g_moverf, g_params.MoverF_0_s2pm);
    g_igm_enabled = false;
    g_igm_valid   = false;
    g_chi_igm_rad[0] = 0.0;
    g_chi_igm_rad[1] = 0.0;

    lvdc_timebase_reset(&g_timebase);
    lvdc_hsl_reset(&g_hsl);
    g_hsl_cutoff_edge_pending = false;

    /* Orbital mode (EDD §5). */
    g_orbital_params = lvdc_orbital_params_as205();
    lvdc_orbital_scheduler_reset(&g_orbital_sched);
    lvdc_orbital_timeline_reset(&g_orbital_tl);
    lvdc_orbital_guidance_reset(&g_orbital_guid);
    lvdc_sc_control_reset(&g_sc_control);
    lvdc_orbital_nav_reset(&g_orbital_nav);
    g_orbital_nav_t4_last_sec = 0.0;
    g_orbital_chi_rad[0] = 0.0;
    g_orbital_chi_rad[1] = 0.0;
    g_orbital_chi_rad[2] = 0.0;
    g_orbital_mls_pending = false;
    g_prev_sc_inertial_after = false;

    /* Open the debug trace if requested. */
    if (g_igm_dbg_fp) { fclose(g_igm_dbg_fp); g_igm_dbg_fp = NULL; }
    const char *dbg_path = getenv("LVDC_IGM_DEBUG_CSV");
    if (dbg_path && *dbg_path) {
        g_igm_dbg_fp = fopen(dbg_path, "w");
        if (g_igm_dbg_fp) {
            fprintf(g_igm_dbg_fp,
                "t_sec,mode,T_1i,T_3i,P_C,tau_1,tau_3,"
                "L_1,J_1,S_1,P_1,Q_1,U_1,L_prime_3,J_prime_3,L_prime_y,"
                "moverf_s,igm_rc,V_mps,phi_i,phi_iT,phi_T,delta_2,"
                "dL_3,L_3,dT_3_prime,"
                "chi_tilde_y,chi_tilde_z,"
                "K_1,K_2,K_3,K_4,"
                "chi_y4,chi_z4,SMCY,SMCZ,"
                "eps_2_active\n");
        }
    }
}

void LVDA_LVDC_compute_outputs(LVDA_LVDC_t* model) {
    if (!model->enabled) {
        return;
    }

    /* Per-tick guard. See docs/LVDC_RK4_REENTRY_REPORT.md: sample_tick
     * is stable across the four RK4 stages of a major step; one-shot
     * work fires on the first call of each new tick. */
    const bool first_call_this_step =
        (model->sample_tick != g_lvdc.last_compute_tick);

    if (first_call_this_step) {
        g_lvdc.last_compute_tick = model->sample_tick;

        /* --- GRR latch (EDD §3.4.3-4, §4.2.3) ---
         * Fire the X_0/V_0 seed, PIPA zero-reset, and G_S_prev seed on
         * the rising edge of the plant's bGRR discrete (sim_t = T_L' +
         * GRR_offset_sec; AS-205: T-5 s per TMX).  bGRR is mirrored into
         * s_bGRR by the plant adapter each step; see lvdc_plant_shim.c. */
        extern int s_bGRR;
        const bool bGRR_now = (s_bGRR != 0);
        if (!s_prev_bGRR && bGRR_now
                && !g_lvdc.sensor.liftoff_latched) {
            double X_0[3], V_0[3];
            lvdc_nav_compute_initial_conditions(&g_params, X_0, V_0);
            lvdc_nav_liftoff_latch(&g_lvdc, &g_params, model->time,
                                   model->inputs.V_m_bar_mps,
                                   X_0, V_0);
        }
        s_prev_bGRR = bGRR_now;

        /* --- Liftoff edge: record first-motion time for T1 base.
         * T1 start remains on bLiftoff rising edge per EDD §4.1. */
        if (!s_prev_bLiftoff && model->inputs.bLiftoff) {
            g_lvdc.tb1.t_liftoff_sec = model->time;
        }
        s_prev_bLiftoff = model->inputs.bLiftoff;

        /* --- Time-base state machine (EDD §4.1) -----------------
         * T1..T4 latched from plant discretes and earlier events.
         * siv_cutoff_edge is driven by the HSL (EDD §4.4.2.4);
         * captured below in the BML gate and consumed here on
         * the following tick. */
        const bool cutoff_edge_this_tick = g_hsl_cutoff_edge_pending;
        g_hsl_cutoff_edge_pending = false;
        lvdc_timebase_step(&g_timebase,
                           model->time,
                           model->inputs.bLiftoff,
                           model->inputs.bSIBPropellantSensorDry,
                           cutoff_edge_this_tick);

        /* Publish T4 elapsed to the shim global so the plant layer
         * (and the orbital modules in Phase B+) can observe it.
         * Zero until the TB4 latch fires on HSL cutoff (§7.2.5). */
        const double t4_sec_now =
            lvdc_timebase_T4_sec(&g_timebase, model->time);
        {
            extern double s_T4_sec;
            s_T4_sec = t4_sec_now;
        }

        /* --- BML gate (EDD §4.1, §4.2.4, §4.3.1) -----------------
         * Nominal 1.6 s cadence. Computed ahead of the orbital block
         * so orbital guidance can run on BML between T4+0 and T4+BN_5
         * per EDD §5.5. */
        const unsigned long long ticks_per_BML =
            bml_ticks_per_BML(model->dt);
        const bool at_BML =
            (ticks_per_BML != 0ULL)
            && ((model->sample_tick % ticks_per_BML) == 0ULL);

        /* --- Orbital mode (EDD §5) ------------------------------
         * Active once TB4 has latched at S-IVB cutoff.
         *   T4+0 .. T4+BN_5 : boost nav continues, orbital guidance
         *                     substitutes for boost guidance on BML.
         *   T4+BN_5 .. EOM  : orbital nav initializes (§5.3) and runs
         *                     at 8 s (§5.4), position extrapolation
         *                     and orbital guidance run at 1 Hz (§5.2). */
        if (g_timebase.started[3] /* TB4 */) {
            lvdc_orbital_passes_t passes;
            lvdc_orbital_scheduler_step(&g_orbital_sched, t4_sec_now,
                                        g_orbital_params.BN_5_sec,
                                        &passes);

            const lvdc_orbital_timeline_row_t *row = NULL;
            lvdc_orbital_timeline_step(&g_orbital_tl, t4_sec_now,
                                       &g_orbital_params, &row);

            double theta_rad[3];
            deg_to_rad_vec(model->inputs.Theta_deg, theta_rad);

            if (g_orbital_tl.mode_changed && row != NULL) {
                g_orbital_guid.mode = row->mode;
                if (row->mode == LVDC_ORB_MODE_CHI_FREEZE) {
                    /* EDD §5.5.1 & Part II Table 1-1 (T4+0):
                     * "Set guidance commands and minor loop guidance
                     * commands to the gimbal angles on the first pass
                     * only. Start a χ freeze." */
                    lvdc_orbital_guidance_set_mode(
                            &g_orbital_guid,
                            LVDC_ORB_MODE_CHI_FREEZE,
                            theta_rad);
                    lvdc_minor_loop_set_chi_prime(&g_minor_loop,
                                                  theta_rad);
                }
            }

            /* --- Orbital navigation (EDD §5.3 + §5.4) ---------------
             * At T4+BN_5 the scheduler fires nav_8s for the first
             * time. On that pass we copy the boost nav state (§5.3).
             * Each subsequent nav_8s pass runs the Scarborough
             * predict-correct (§5.4.1). Position extrapolation runs
             * at 1 Hz (passes.guidance_1hz, §5.2 & Eq. 5.4.1). */
            if (passes.nav_8s) {
                if (!g_orbital_nav.initialized) {
                    /* §5.3 — seed from boost nav. V_S = V_m + V_0 +
                     * V_Sg per Eq. 4.3.5. */
                    double V_S_seed[3];
                    lvdc_nav_compute_V_S(&g_lvdc, V_S_seed);
                    lvdc_orbital_nav_initialize(&g_orbital_nav,
                                                g_lvdc.nav.X_S,
                                                V_S_seed,
                                                g_lvdc.nav.G_S);
                } else {
                    lvdc_orbital_nav_integrate_8s(&g_orbital_nav,
                                                  &g_params);
                }
                g_orbital_nav_t4_last_sec = t4_sec_now;
            }

            const bool run_orb_guid =
                g_orbital_tl.mode_changed
                || passes.guidance_1hz
                || (!g_orbital_sched.orbital_mode_active && at_BML);

            if (g_orbital_nav.initialized && run_orb_guid) {
                const double T_SON =
                    t4_sec_now - g_orbital_nav_t4_last_sec;
                lvdc_orbital_nav_extrapolate(&g_orbital_nav, T_SON);

                /* Mirror live orbital nav state to --igm-trace shims
                 * now that boost nav has handed off (§5.3). */
                extern double s_XS[3], s_VS[3], s_V_S_mag_mps;
                for (int i = 0; i < 3; i++) {
                    s_XS[i] = g_orbital_nav.R_OG[i];
                    s_VS[i] = g_orbital_nav.V[i];
                }
                s_V_S_mag_mps = g_orbital_nav.V_mag;
            }

            const double *X_for_guid = g_orbital_nav.initialized
                                        ? g_orbital_nav.R_OG
                                        : g_lvdc.nav.X_S;

            if (run_orb_guid) {
                lvdc_orbital_guidance_step(&g_orbital_guid,
                                           X_for_guid,
                                           g_orbital_nav.initialized
                                               ? g_orbital_nav.V
                                               : g_lvdc.nav.V_Sg,
                                           g_igm.MS4,
                                           row,
                                           NULL);
                g_orbital_mls_pending = true;
            }

            /* S/C Control (§5.5.5, §5.5.5.1, §5.5.5.2). Arbitrate
             * against the nominal orbital guidance output held in
             * g_orbital_guid.chi_rad so overrides never feed back
             * into nominal state. */
            extern int s_bDI9_sc_control;
            lvdc_sc_control_outputs_t sc_out;
            lvdc_sc_control_step(&g_sc_control,
                                 s_bDI9_sc_control != 0,
                                 g_orbital_guid.chi_rad,
                                 theta_rad,
                                 X_for_guid,
                                 g_igm.MS4,
                                 row,
                                 g_orbital_tl.mode_changed,
                                 &sc_out);
            if (sc_out.override_chi) {
                g_orbital_chi_rad[0] = sc_out.chi_out_rad[0];
                g_orbital_chi_rad[1] = sc_out.chi_out_rad[1];
                g_orbital_chi_rad[2] = sc_out.chi_out_rad[2];
                if (sc_out.mc27_bit17_inertial_after_sc
                        && !g_prev_sc_inertial_after) {
                    /* §5.5.5.1 Eq. 5.5.7: set minor-loop χ' = θ'. */
                    lvdc_minor_loop_set_chi_prime(&g_minor_loop,
                                                  sc_out.chi_out_rad);
                }
            } else {
                g_orbital_chi_rad[0] = g_orbital_guid.chi_rad[0];
                g_orbital_chi_rad[1] = g_orbital_guid.chi_rad[1];
                g_orbital_chi_rad[2] = g_orbital_guid.chi_rad[2];
            }
            g_prev_sc_inertial_after = sc_out.mc27_bit17_inertial_after_sc;

            /* Publish §5 state bits. */
            extern int s_orbital_mode;
            extern int s_MC27_bit10_track_local_ref;
            extern int s_MC27_bit11_inertial_hold;
            extern int s_MC27_bit12_sc_control;
            extern int s_MC27_bit15_grf;
            s_orbital_mode = g_orbital_sched.orbital_mode_active ? 1 : 0;
            s_MC27_bit10_track_local_ref =
                (g_orbital_guid.mode == LVDC_ORB_MODE_TRACK_LOCAL_REF
                 && !sc_out.sc_control_active
                 && !sc_out.mc27_bit16_tlr_after_sc
                 && !sc_out.mc27_bit17_inertial_after_sc)
                    ? 1 : 0;
            s_MC27_bit11_inertial_hold =
                ((g_orbital_guid.mode == LVDC_ORB_MODE_CHI_FREEZE
                  || g_orbital_guid.mode == LVDC_ORB_MODE_INERTIAL_HOLD
                  || g_orbital_guid.mode == LVDC_ORB_MODE_INERTIAL_HOLD_OF_LR)
                 && !sc_out.sc_control_active
                 && !sc_out.mc27_bit16_tlr_after_sc
                 && !sc_out.mc27_bit17_inertial_after_sc)
                    ? 1 : 0;
            s_MC27_bit12_sc_control =
                sc_out.sc_control_active ? 1 : 0;
            s_MC27_bit15_grf = sc_out.mc27_grf ? 1 : 0;
            extern int s_MC27_bit16_tlr_after_sc;
            extern int s_MC27_bit17_inertial_hold_after_sc;
            s_MC27_bit16_tlr_after_sc =
                sc_out.mc27_bit16_tlr_after_sc ? 1 : 0;
            s_MC27_bit17_inertial_hold_after_sc =
                sc_out.mc27_bit17_inertial_after_sc ? 1 : 0;
        }

        /* Update T1_sec (time since liftoff). Stays at zero until the
         * bLiftoff edge fires. The GRR latch (bGRR edge) sets
         * sensor.liftoff_latched but does not start T1 — T1 is strictly
         * time-since-first-motion per EDD §4.1. */
        if (g_lvdc.tb1.t_liftoff_sec > 0.0) {
            g_lvdc.tb1.T1_sec = model->time - g_lvdc.tb1.t_liftoff_sec;
            if (g_lvdc.tb1.T1_sec < 0.0) g_lvdc.tb1.T1_sec = 0.0;
        } else {
            g_lvdc.tb1.T1_sec = 0.0;
        }

        /* Boost navigation runs on BML until T4+BN_5 handoff to
         * orbital navigation (EDD §5.1, §5.3). */
        if (at_BML && g_lvdc.sensor.liftoff_latched
                && !g_orbital_nav.initialized) {
            lvdc_nav_bml_step(&g_lvdc,
                              &g_params,
                              model->inputs.V_m_bar_mps,
                              model->time);

            /* Mirror nav-side state into the plant shim globals
             * so SaturnIBPlantObliq's --igm-trace emission has
             * live values. See lvdc_plant_shim.c. */
            extern double s_V_Sg[3];
            extern double s_G_S_prev[3];
            extern double s_XS[3], s_VS[3], s_V_S_mag_mps;
            extern double s_V_m[3], s_V_S_init[3];
            extern double s_MES_DCM[3][3];
            double V_S_trace[3];
            lvdc_nav_compute_V_S(&g_lvdc, V_S_trace);
            const double V_S_mag_trace =
                lvdc_nav_compute_V_S_magnitude(&g_lvdc);
            for (int i = 0; i < 3; i++) {
                s_V_Sg[i]     = g_lvdc.nav.V_Sg[i];
                s_G_S_prev[i] = g_lvdc.nav.G_S_prev[i];
                s_XS[i]       = g_lvdc.nav.X_S[i];
                s_VS[i]       = V_S_trace[i];
                s_V_m[i]      = g_lvdc.sensor.V_m_mps[i];
                s_V_S_init[i] = g_lvdc.sensor.V_S_init[i];
                for (int k = 0; k < 3; k++) {
                    s_MES_DCM[i][k] = model->inputs.MES_DCM[i][k];
                }
            }
            /* One-shot MES_DCM dump on first BML with liftoff
             * latched — supports the off-line frame-rotation check. */
            {
                static bool s_mes_dumped = false;
                const char *mes_path = getenv("LVDC_MES_DCM_DUMP");
                if (!s_mes_dumped && mes_path && *mes_path) {
                    FILE *mf = fopen(mes_path, "w");
                    if (mf) {
                        fprintf(mf, "%.17g,%.17g,%.17g\n%.17g,%.17g,%.17g\n%.17g,%.17g,%.17g\n",
                            s_MES_DCM[0][0], s_MES_DCM[0][1], s_MES_DCM[0][2],
                            s_MES_DCM[1][0], s_MES_DCM[1][1], s_MES_DCM[1][2],
                            s_MES_DCM[2][0], s_MES_DCM[2][1], s_MES_DCM[2][2]);
                        fclose(mf);
                        s_mes_dumped = true;
                    }
                }
            }
            s_V_S_mag_mps = V_S_mag_trace;

            /* (M/F)_S smoothing per EDD §4.2.5 Eq. 4.2.11. Runs
             * every BML once liftoff has latched. */
            const double moverf_s =
                lvdc_moverf_step(&g_moverf,
                                 model->inputs.V_m_bar_mps,
                                 g_lvdc.sensor.dT_BML_sec,
                                 g_params.MFK,
                                 g_params.MoverF_s_limit_s2pm,
                                 g_params.MoverF_s_rate_limit_per_BML);

            /* Publish the IGM-enable latch and HSL-entry bias to
             * the --igm-trace shims. T_HSL_bias is a static preset
             * pair; publish both now and update T_3_eff below. */
            {
                extern int    s_igm_enabled;
                extern double s_T_HSL_bias_sec;
                s_igm_enabled    = g_igm_enabled ? 1 : 0;
                s_T_HSL_bias_sec = g_params.T_HSL_sec
                                 + g_hsl.delta_T_b_sec;
            }

            /* IGM enable latch (Phase D fallback: T1-based). When
             * the Phase D time-base state machine lands, swap this
             * for a T3-based enable (T3 + igm_enable_from_T3_sec). */
            if (!g_igm_enabled
                && g_params.igm_enable_from_T1_sec > 0.0
                && g_lvdc.tb1.T1_sec >= g_params.igm_enable_from_T1_sec) {
                lvdc_igm_presets_from_params(&g_params, &g_igm_presets);
                lvdc_igm_init(&g_igm, &g_igm_presets);
                /* EDD §4.2.6 — re-prime the (M/F)_S filter with
                 * (M/F)_0 at IGM initiation ("initialized at T0+0").
                 * Continuous run from liftoff accumulates S-IB-phase
                 * samples through staging and the IIR filter swings
                 * negative during the (M/F) step from 0.02 to 0.125
                 * at S-IVB ignition — producing invalid tau_1 for
                 * ~37 seconds after IGM enable without a re-prime. */
                lvdc_moverf_prime(&g_moverf, g_params.MoverF_0_s2pm);
                g_igm_enabled = true;
            }

            /* IGM compute (once per BML when enabled). Output
             * chi_y, chi_z are latched into g_chi_igm_rad for the
             * minor loop.
             *
             * EDD §4.4.2.4 (Rev-C addition, mirrored in the Rev-K
             * Event Sequence Timeline Table 1-1 THSL+ΔT_b row):
             * "On the first pass through the HSL, IGM guidance
             * commands must be frozen to their last computed
             * values". Gate the IGM update on `!lvdc_hsl_active` so
             * g_chi_igm_rad holds the last pre-HSL chi throughout
             * the HSL window. See memory/project_hsl_igm_freeze_
             * missing.md. The BML-rate V_mag sample is still
             * computed below for the HSL velocity polynomial. */
            double V_S[3];
            lvdc_nav_compute_V_S(&g_lvdc, V_S);
            const double V_mag = lvdc_nav_compute_V_S_magnitude(&g_lvdc);
            int rc = 0;
            if (g_igm_enabled && !lvdc_hsl_active(&g_hsl)) {
                double chi_y = 0.0, chi_z = 0.0;
                rc = lvdc_igm_update(
                    &g_igm,
                    g_lvdc.sensor.dT_BML_sec,
                    V_mag,
                    moverf_s,
                    g_lvdc.nav.X_S,
                    V_S,
                    g_lvdc.nav.G_S,
                    g_lvdc.sensor.FoverM_axis[0],
                    g_lvdc.sensor.FoverM_axis[1],
                    g_lvdc.sensor.FoverM_axis[2],
                    &chi_y, &chi_z);
                if (rc == 0) {
                    g_chi_igm_rad[0] = chi_y;
                    g_chi_igm_rad[1] = chi_z;
                    g_igm_valid = true;
                }
                /* rc != 0 means a domain error; the pipeline below
                 * falls back to preigm until g_igm_valid latches.
                 * Once valid, we hold the last good chi on any
                 * subsequent transient error. */
            }
            if (g_igm_enabled) {

                /* Publish the running time-to-go-to-cutoff and refined
                 * |V_S| for --igm-trace. Once HSL is active, its own
                 * prediction (`g_hsl.T_3i_hsl_sec`) is what drives the
                 * fire decision, so expose that; otherwise expose the
                 * IGM's T_3i. */
                {
                    extern double s_T_3_eff_sec;
                    extern double s_V_S_mag_mps;
                    s_T_3_eff_sec = lvdc_hsl_active(&g_hsl)
                                  ? lvdc_hsl_T_3i(&g_hsl)
                                  : g_igm.T_3i_sec;
                    s_V_S_mag_mps = V_mag;
                }

                /* Debug trace of IGM internals. */
                if (g_igm_dbg_fp) {
                    fprintf(g_igm_dbg_fp,
                        "%.4f,%d,%.4f,%.4f,%.4f,"
                        "%.6g,%.6g,"
                        "%.6g,%.6g,%.6g,%.6g,%.6g,%.6g,"
                        "%.6g,%.6g,%.6g,"
                        "%.6g,%d,%.6g,%.9g,%.9g,%.9g,%.6g,"
                        "%.6g,%.6g,%.6g,"
                        "%.9g,%.9g,"
                        "%.9g,%.9g,%.9g,%.9g,"
                        "%.9g,%.9g,%.9g,%.9g,%d\n",
                        model->time,
                        (int)g_igm.mode,
                        g_igm.T_1i_sec, g_igm.T_3i_sec, g_igm.P_C_sec,
                        g_igm.trace.tau_1, g_igm.trace.tau_3,
                        g_igm.trace.L_1, g_igm.trace.J_1, g_igm.trace.S_1,
                        g_igm.trace.P_1, g_igm.trace.Q_1, g_igm.trace.U_1,
                        g_igm.trace.L_prime_3, g_igm.trace.J_prime_3,
                        g_igm.trace.L_prime_y,
                        moverf_s, rc, V_mag,
                        g_igm.trace.phi_i, g_igm.trace.phi_iT, g_igm.trace.phi_T,
                        g_igm.trace.delta_2,
                        g_igm.trace.dL_3, g_igm.trace.L_3,
                        g_igm.trace.dT_3_prime,
                        g_igm.trace.chi_tilde_y, g_igm.trace.chi_tilde_z,
                        g_igm.trace.K_1, g_igm.trace.K_2,
                        g_igm.trace.K_3, g_igm.trace.K_4,
                        g_igm.chi_y4_rad, g_igm.chi_z4_rad,
                        g_igm.smc.SMCY, g_igm.smc.SMCZ,
                        g_igm.trace.eps_2_active);
                }

                /* HSL BML pass (EDD §4.4.2.4). Runs Eqs. 4.4.88-94
                 * once per BML to maintain the 3-sample V history,
                 * compute ΔT_b, check entry, and refine the
                 * predicted T_3i. Normally the cutoff edge is
                 * detected in the minor-loop pass below, but EDD
                 * ¶528 says a refined T_3i < 20 ms must fire
                 * immediately — the BML step returns true in that
                 * case so we don't wait the minor-loop interval. */
                const bool bml_fire_now = lvdc_hsl_bml_step(
                    &g_hsl,
                    model->time,
                    V_mag,
                    g_igm.T_3i_sec,
                    g_params.T_HSL_sec,
                    g_params.V_GRD_mps,
                    g_params.BN_1_sec,
                    g_params.target_V_T_mps,
                    g_params.DeltaV_b_mps);
                if (bml_fire_now) {
                    g_hsl_cutoff_edge_pending = true;
                    lvdc_igm_cutoff(&g_igm);
                }
            }
        }

        /* --- Attitude command pipeline --------------------------
         * Runs once per minor loop: 40 ms (25 Hz) during boost and
         * T4+0..T4+BN_5 (EDD §8.1), switching to 100 ms (10 Hz) at
         * T4+BN_5 (EDD §5.2 & Part II Table 1-1). Between minor
         * loops the DAC output is latched. */
        const double minor_period_sec = g_orbital_sched.orbital_mode_active
            ? g_orbital_params.minor_loop_period_orb_sec
            : 0.04;
        const unsigned long long minor_ticks =
            minor_loop_ticks_for_period(model->dt, minor_period_sec);
        const bool at_minor =
            (minor_ticks != 0ULL)
            && ((model->sample_tick % minor_ticks) == 0ULL);
        if (at_minor) {
            const double dt_minor = (double)minor_ticks * model->dt;
            /* N (EDD §8.3.1) depends on flight phase:
             *   - Orbital mode (T4 >= BN_5): 1 Hz guidance / 10 Hz
             *     minor loop -> N = 10 (MS25DT), fresh_mls latched
             *     from passes.guidance_1hz / mode_changed.
             *   - IGM & T4+0..BN_5: 1.6 s BML / 25 Hz minor loop ->
             *     N = 40 (MS25DT), fresh_mls on BML (or mode_changed).
             *   - Pre-IGM time-tilt: polynomial re-evaluated every
             *     minor loop -> N = 1, fresh_mls = true. */
            int  minors_per_mls;
            bool fresh_mls;
            if (g_orbital_sched.orbital_mode_active) {
                minors_per_mls = g_orbital_params.minors_per_mls_orb;
                fresh_mls      = g_orbital_mls_pending;
                g_orbital_mls_pending = false;
            } else {
                const int minors_per_mls_boost = (minor_ticks != 0ULL)
                    ? (int)(ticks_per_BML / minor_ticks)
                    : 0;
                const bool igm_active = (g_igm_enabled && g_igm_valid);
                minors_per_mls = igm_active ? minors_per_mls_boost : 1;
                fresh_mls = igm_active
                    ? (at_BML || g_orbital_mls_pending)
                    : true;
                g_orbital_mls_pending = false;
            }
            step_attitude_pipeline(model, dt_minor,
                                   fresh_mls, minors_per_mls);

            /* HSL minor-loop pass (EDD §4.4.2.4 ¶7). Decrement
             * T_3i_hsl by 40 ms and fire cutoff when it drops
             * below 60 ms. */
            if (lvdc_hsl_minor_step(&g_hsl, dt_minor)) {
                g_hsl_cutoff_edge_pending = true;
                lvdc_igm_cutoff(&g_igm);
            }
        }
    }

    /* Always re-publish outputs. Safe under RK4 re-entry — the four
     * calls per major step see the same g_lvdc state and produce
     * the same outputs. */
    publish_outputs(model);
}

void LVDA_LVDC_update_memory_states(LVDA_LVDC_t* model) {
    if (!model->enabled) {
        return;
    }

    /* Called exactly once per major step, after the RK4 combine.
     * Phase B.4: nav state has already advanced inside
     * compute_outputs's per-tick-guard scope; no per-step bookkeeping
     * is required here yet. Future work (timebases, IGM mode machine)
     * lives here. */
    g_lvdc.last_memory_tick = model->sample_tick;
}

void LVDA_LVDC_evaluate_enable_states(LVDA_LVDC_t* model) {
    if (!model->enabled) {
        return;
    }

    /* The old snapshot writes dozens of nested enable flags here for
     * its codegen-shaped enable sub-system scopes. The rewrite does
     * not use those flags; it schedules by time and mode directly.
     * No-op. */
}
