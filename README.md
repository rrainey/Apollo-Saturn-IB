# Apollo-Saturn-IB

## What is this project?

This is an engineering-grade simulation of the Apollo-7 (AS-205) Saturn IB launch.

This simulation includes launch vehicle modeling and simulations of both the Saturn Instrument Unit and elements of the CSM Apollo Guidance Computer. The vehicle dynamics and Launch Vehicle Digital Computer guidance are C code generated from an [Obliq-2](https://github.com/rrainey/obliq-2) model.

The Saturn launch vehicle modeling is based almost entirely on Apollo-era NASA and IBM engineering references.

This repository ships the plant and the CMC bridge as two static libraries (`saturnib`, `saturnib_cmc`) plus one executable:

- **`batch_sim`** runs headless from a JSON file as fast as the CPU allows (about 150× real time), and writes a final-state JSON and a 1 Hz CSV. Runs are deterministic. No AGC in the loop.

I also constructed a man-in-the-loop simulation that adds the Apollo Guidance Computer and Command Module visuals.  That simulation adds a DSKY and FDAI panel. It has moved to the [DSKY-matic](https://github.com/rrainey/DSKY-matic) project, where it links against the libraries built here and runs as `dskymatic-studio` (desktop) or `dskymatic-headless` (Raspberry Pi hardware). See the DSKY-matic README for the interactive run and launch choreography.


## Why did I build this simulation?

I was a child of Apollo. I was an elementary school student in the era of Gemini and Apollo. I have always been fascinated by spaceflight.

In the late 90's and early 2000's, I worked as a flight and space simulation consultant.  For several years in that time, I worked full-time for a boutique DoD contractor, primarily engaged in building flight and space simulators for training and feasibility studies. That work frequently involved referring back to NASA/NACA papers posted on the NASA Technical Reports Server ([NTRS](https://ntrs.nasa.gov)).  Through that work, I was impressed with the detailed information available on-line about the Apollo program.  I set out to see if I could create an engineering-grade simulation solely from historical documents (the NTRS-kind, not the ["Galaxy Quest"](https://www.imdb.com/title/tt2570364/) variety).

The earliest versions of the simulation were Simulink-based, as I had access to that excellent application at work. That version was detailed but incomplete and buggy. I put it down for many years.

Earlier this year (2026), I resurrected my old work and used Claude Opus to convert my original model to [`obliq-2`](https://github.com/rrainey) format.  With that running, I then leveraged Claude again to do a detailed comparison with the original NASA-published simulation results prepared for Apollo 7.  Claude Opus did an excellent job and, with some guidance from me, was able to debug the model to obtain excellent agreement with the NASA launch prediction model.

The project is a curiosity mostly.  But it does demonstrate the excellent level of historical detail published by NASA and its contractors around the Apollo Program.  So, this is really about those men and women and the incredible feat that they pulled off, "for all mankind."

**Runtime assets** needed only by the interactive panel (AGC ROM `Colossus249.bin`, PAD-load text files, downlink-spec TSVs, panel scene JSON, textures, and the stylized-Earth GSHHG binaries) now live in `DSKY-matic/data/` rather than here. Only `batch_sim`'s scenario files (`data/examples/`) remain in this repo. The legacy `apolloa` target is still present under `-DBUILD_GUI=ON` for back-compat but is otherwise deprecated — it requires those data files to be provided at the runtime CWD.

## Simulation Fidelity

The simulation is validated against the pre-flight operational trajectory in NASA TM-X-62831, *AS-205/CSM-101 Launch Vehicle Operational Trajectory, Revision 1*. The LVDC guidance implementation integrates sensor data (ST-124M stabilized platform PIPAs) per EDD §4.3.1 Eqs. 4.3.1-5; no plant state vectors are read directly by the LVDC side. The plumbline navigation frame (PASCs 13 per NASA MSC MA-1461) is anchored at nominal Guidance Reference Release — now a configurable scenario input `GRR_offset_sec` (AS-205 default −5.0 s per TM-X-62831), feeding both the top-level `MES_Transform` and `Initial_Conditions` subsystems — and the LVDC X_0 / V_0 initial state is constructed from EDD Eqs. 3.4.3 / 3.4.4 directly, so the frame is consistent through the plant's state integrator, the ST-124M platform, and the LVDC's S-frame integration.

### Dominant-signal fidelity: PASCs 13 state vector at S-IVB cutoff

The sharpest fidelity check against TM-X-62831 is the Table 4 PASCs 13 position/velocity columns, which pin direction as well as magnitude. Table 4 is defined at "S-IVB Stage End Conditions of Flight" — post-tailoff. The sim's HSL fires cutoff in the BML window starting at flight time 615.20 s (0.57 s after TMX's 614.63 s GCS reference); the LVDC's own \|V_S\| then rises through tailoff. The sample below is taken at the post-tailoff BML (sim time 916.80 s, flight time 616.80 s, 2.17 s past the TMX reference instant). Most of the X_S / Z_S residuals are pure along-track timing (~1.0 s behind TMX downrange at ~7.4 km/s).

| Component (PASCs 13) | TM-X-62831 Table 4 | Simulation | Residual |
|---|---:|---:|---:|
| X_S | 6,258,278 m | 6,260,754 m | +2,476 m |
| Y_S | 144,698 m | 144,273 m | −425 m |
| Z_S | 2,092,098 m | 2,084,857 m | −7,241 m |
| DX | −2,472.80 m/s | −2,463.77 m/s | +9.03 m/s |
| DY | 412.48 m/s | 412.30 m/s | −0.18 m/s |
| DZ | 7,365.73 m/s | 7,367.89 m/s | +2.16 m/s |
| \|V\| | 7,780.67 m/s | 7,779.85 m/s | −0.82 m/s |

The LVDC's own \|V_S\| magnitude is within 0.82 m/s of TMX (and within 0.42 m/s of plant \|V_e\|). The plant \|V_e\| residual (below) closed from −5.53 m/s to −0.40 m/s across the GRR anchor move from T−17 s to T−5 s (`c3e3ac8`), the LVDC `bGRR` latch + trap-integration startup fixes, and the subsequent liftoff `q_ECI_0` (`83830e2`) and plant J2 gravity vector (`3746e5f`) fixes.

### Scalar cutoff summary

The scalar cutoff magnitude row is useful at a glance but does not detect frame rotation. It is retained for continuity:

| Metric at S-IVB cutoff | TM-X-62831 target | Simulation | Residual |
|---|---|---|---|
| Space-fixed velocity (plant \|V_e\| at sim_t=916.80) | 7780.67 m/s | 7780.27 m/s | −0.40 m/s |
| Altitude (Fischer geocentric-radial) | 227.94 km | 227.78 km | −0.16 km |
| HSL cutoff fire (sim time; flight time) | n/a | 915.20 s / 615.20 s | — |

For context, the operational Saturn IB program expected a nominal ±3σ cutoff velocity dispersion on the order of a few m/s. The −0.40 m/s plant \|V_e\| residual and −0.16 km cutoff altitude residual sit comfortably inside that envelope. This closed from −5.53 m/s across the GRR anchor move (`GRR_offset_sec = −5.0`, 2026-11-23), the LVDC `bGRR` latch with trap-startup fixes (`t_latch_sec`, seeded `G_S_prev`), and the 2026-12-23 liftoff `q_ECI_0` and plant J2 gravity vector fixes (`83830e2`, `3746e5f`). The LVDC \|V_S\| and plant \|V_e\| now agree to within 0.42 m/s at the post-tailoff BML (`sim_t = 916.80 s`); the previously-tracked plant-vs-LVDC magnitude gap (memory `project_lvdc_plant_integration_drift.md`) is resolved. The HSL side was re-audited against EDD §4.4.2.4 on 2026-11-19 — see the "HSL EDD-fidelity fixes" note under *Mid-flight fit* below.

### Mid-flight fit

The cutoff residuals are closed-loop (driven to V_T by the Iterative Guidance Mode) and insensitive to mid-flight trajectory errors. Measured velocity residuals vs TM-X-62831 Table 5 at key events (plant \|V_e\| evaluated at the exact TM event flight time):

| Event | Flight time | TM \|V\| | Sim \|V\| | Residual | Alt residual |
|---|---|---|---|---|---|
| Max Q | 75.0 s | 742.13 m/s | 743.64 m/s | +1.51 m/s | +0.30 km |
| IECO | 140.11 s | 2267.77 m/s | 2254.55 m/s | −13.22 m/s | −0.48 km |
| OECO | 143.11 s | 2325.01 m/s | 2321.71 m/s | −3.30 m/s | −0.52 km |
| IGM initiation | 168.25 s | 2377.53 m/s | 2369.90 m/s | −7.63 m/s | −0.76 km |

Altitude columns (sim and TMX) use Fischer geocentric-radial altitude. TMX Table 5/7 provides IECO/OECO/Max Q rows directly (ALT column, metres); the IGM initiation row is linearly interpolated between TMX Table 7 rows 163.11 s and 170.00 s because 168.25 s is not an explicit row. After removing the spurious liftoff quaternion jump (`83830e2`) and fixing the plant J2 gravity vector (`3746e5f`), mid-flight altitude residuals cross from +0.30 km at Max Q to ~−0.5 km at IECO/OECO (see `memory/project_sib_altitude_bias.md` for the H-1 thrust/altitude coupling). The pitch command polynomial itself matches TMX Appendix B Table 2B within 0.005° at every 2 s sample.

The current mid-flight shape reflects:

- Axial-force coefficient `CA_T` rebased to Langley 1965 wind-tunnel data (NASA TN D-2829) for Mach 0–1.25; the Mach 1.5–6 supersonic tail is from the same reference with the end-points retained from the previous reconstruction. See `memory/project_cat_from_tnd2829.md`. Authoritative supersonic references (NASA TM-X-53423, TMX-53657, R-AERO-AD-68-25) are not in the repo; revisit if acquired.
- Per-engine H-1 thrust gains in `model/saturn_ib_stack.json` are composed as `(TM-X-62831 Table 11 measured per-engine SL thrust ÷ Reference-2 curve t=0 value) × 1.004 × 0.99`, where the ×1.004 is the TM-X-62831 §V.A systematic flight-vs-ground bias and the ×0.99 is an empirical ~−1% de-rate to center the mid-flight residuals (the Reference-2 curve bakes altitude boost into the time axis; applying the per-engine measured-SL ratio uniformly over-boosts the altitude-dependent component). A proper structural fix would split thrust into `F_vac(t) × chamber_scale_i − P_amb(h_actual) × A_exit` (A_exit ≈ 1.4 m² back-solved from the curve). See `memory/project_h1_thrust_gain_provenance.md`.
- J-2 engine Isp transition from 423.28 s (high thrust) to 431.67 s (low thrust) per TM-X-62831 Table 11.
- `(M/F)_S` FIR filter history and `Rate_Limiter_0_005` state are seeded to the current raw 1/|a| sample on IGM enable rising edge. EDD §4.2.11 is a pure FIR with no slew cap; the modeled rate limiter is an obliq-2 model artifact whose cold-start lag (~5 BMLs to catch up from the S-IB→S-IVB staging coast step) was producing an 8° Chi-Y pitch-up transient on the first IGM BMLs. Seeding on IGM enable removes that transient.
- **HSL EDD-fidelity fixes (2026-11-19).** Two EDD §4.4.2.4 transcription corrections in `lvdc_hsl.c`: (1) Eq. 4.4.91 computes A'' as `[(V−V')·ΔT' − (V'−V'')·ΔT] / [ΔT·ΔT'·(ΔT+ΔT')]` — both OCR renderings of the EDD typeset form garble the denominator; derive from Eq. 4.4.92 (`A' = A''·ΔT + (V−V')/ΔT`), which both OCRs agree on. (2) Fire logic now honors ¶520 ("fire when real_clock ≥ T_CO" → T_3i_hsl ≤ 0 in minor loop) and ¶528 (BML's refined T_3i < 20 ms fires immediately), replacing the previous "fire at T_3i < 60 ms" shortcut.
- **Minor-loop phase-dependent /N interpolation (2026-11-20).** `lvdc_minor_loop.c` applies the EDD §8.3.1 authoritative form Δχ' = (χ − χ') / N. The caller passes N = 40 (EDD §15 MS25DT) with fresh_mls = at_BML during IGM, where χ only refreshes at MLS cadence — this removes the 1.6 s BML-locked Psi_pitch_deg oscillation (post-fix pp = ±1 D/A LSB). During pre-IGM time tilt the caller passes N = 1 with fresh_mls = true every minor loop, because the χ_y polynomial re-evaluates each minor and EDD §4.4.1.2 requires χ' to stay within ±0.1° of the polynomial (the /40 lag would violate that spec by ~10× at AS-205 pitch rates). The magnitude clamp (1 deg/s per axis) remains in both phases. Both rewrite and the legacy hand-edited MDL previously used a rate-saturation shortcut; the MDL side is unchanged.
- **Plant J2 gravity term fix (2026-11-20).** The `Earth_Gravity_Model` subsystem in `model/saturn_ib_stack.json` (replicated across `On_Pad`, `S_IB_Stage`, `S_IVB_Stage`) passed `z/r = sin(lat_geocentric)` into a `trig/asin` block, yielding `5·lat_radians` in the oblate factor instead of the physically correct `5·sin²(lat)`. Replaced each `trig/asin` block with a `square` block and regenerated via `OBLIQ_ROOT=~/src/obliq-2 lib_SaturnIBObliq/scripts/regen-fullstack.sh`. Effect: mid-S-IB altitude bias dropped from ~+0.85 km to ~+0.57 km, SECO altitude residual +6.41 km → +2.36 km, cutoff \|V_e\| residual −7.71 → −5.53 m/s.
- **Liftoff `S_IB_Stage.q_ECI_0` continuity fix (2026-12-23, commit `83830e2`).** Rewired `S_IB_Stage`'s initial attitude quaternion from sim-epoch `Initial_Conditions.q_ECI_0` to live `On_Pad.q_ECI`, removing the 1.25° (300 s of Earth rotation) attitude discontinuity at liftoff that had injected a spurious +7.86 m/s vertical velocity kick when Stage 1 activated.
- **Plant J2 gravity Mux & vector `Bias2` fix (2026-12-23, commit `3746e5f`).** Resolved the two remaining bugs in all three `Earth_Gravity_Model` subsystems (`On_Pad`, `S_IB_Stage`, `S_IVB_Stage`): corrected the `Mux` axis order from `[5z²/r²−3, 5z²/r²−1, 5z²/r²−1]` to `[5z²/r²−1, 5z²/r²−1, 5z²/r²−3]` (putting the `−3` oblate term on ECI Z rather than X) and replaced the scalar `Bias2` (which collapsed `Product3[3]` to its first element) with a 3-vector `+ [1, 1, 1]` sum. Effect: LVDC-vs-plant cutoff velocity agreement tightened from 1.1 m/s to 0.42 m/s, cutoff Fischer altitude residual dropped from +0.54 km to −0.16 km, and Table 8 orbital altitude residual dropped from +503 m to −169 m.

The guidance loop runs on the Equation Defining Document cadences: the Boost Major Loop (BML) at 1.6 s and the HSL minor loop at 40 ms. The HSL cutoff decision uses the Eq. 4.4.91-94 velocity polynomial with a 3-sample V-history refreshed on BML boundaries; the ΔV_b = 7.2381 m/s and V_T = 7780.67 m/s presettings come from EDD Part II Table 1-3.

**Altitude convention.** The altitude rows above use Fischer-1960 geocentric-radial altitude (from the `s2_h_fischer_m` CSV column), matching TM-X-62831's own altitude definition. Native `OUT11[2]`, `OUT12[2]`, `OUT22[2]` continue to carry WGS-84 geodetic altitude for the GUI and other consumers. Fischer and WGS-84 differ by ~30 m on orbit, so matching TM-X-62831's ellipsoid matters at the current −0.16 km cutoff residual level. See [`docs/ALTITUDE_CONVENTIONS.md`](docs/ALTITUDE_CONVENTIONS.md).

**Frame-anchor history.** Prior to the Issue #4 resolution the plant's `MES_Transform` was anchored at the scenario sim-epoch (= liftoff − `T_L_prime_sec`) rather than at nominal GRR. That produced a 1.25° orthogonal rotation (ω_E · T_L' at R≈6,600 km → ≈115 km) in the PASCs 13 state vector, which went undetected by the scalar `|V|` cutoff summary because rotating a velocity vector preserves its magnitude. The initial Issue #4 fix hardcoded a 17-second shift back from liftoff; on 2026-11-23 that literal was parameterized as a scenario-driven `GRR_offset_sec` top-level input (default −5.0 s for AS-205 per TM-X-62831) feeding both the top-level `MES_Transform` and `Initial_Conditions` subsystems. Later the same day the LVDC's GRR latch migrated from the `bLiftoff` rising edge to a new `bGRR` plant discrete (fires at `sim_t = T_L' + GRR_offset_sec`), with first-BML trap-startup fixes in `lvdc_nav` (`t_latch_sec` for actual elapsed-time dT, and `G_S_prev` seeded to gravity at X_0) so the 5 s pad-hold's V_m and V_Sg integrals cancel exactly. Together these changes closed the plant \|V_e\| residual from −5.53 to −0.36 m/s and the PASCs 13 Z_S position residual from −5,222 m to −3,776 m. See [`docs/FRAME_ANCHOR_AUDIT.md`](docs/FRAME_ANCHOR_AUDIT.md) and [`docs/FRAME_ANCHOR_BRANCH_NOTES.md`](docs/FRAME_ANCHOR_BRANCH_NOTES.md) for the investigation trace.

**EDD reference documents.** The Rev-A EDD Parts I and II, both Rev-C and Rev-K change documents for Parts I-II, the TM-X-62831 primary reference, and the TM-X-53956 wind reference all sit under `reference/` with Chandra OCR text alongside. The Rev-K Parts III-IV PDF (540 pages, 128 MB) exceeds GitHub's per-file limit; the OCR'd Markdown is in-repo, but the source PDF must be fetched from the Apollo document archive at <https://www.ibiblio.org/apollo/> and saved to `reference/lvdc_edd_saturn_ib_parts_iii_iv_rev_k.pdf`. See [`reference/README.md`](reference/README.md) for the full list.

### Post-cutoff orbital mode

The EDD §5 "Orbital Navigation and Guidance" implementation covers the first ~7 minutes after S-IVB cutoff (the tm-x-62831 scenario runs to sim_t 1330 s = T4 + 415 s):

- **§5.5.1 χ-Freeze** from T4+0 captures the ST-124M gimbal angles into both χ and minor-loop χ' (EDD §5.5.1, Part II Table 1-1) to hold the cutoff attitude inertially. Boost-phase output stays bit-identical through SECO (sim_t 914 s).
- **§5.5.3 Track Local Reference** fires at T4+20 s per TMX Table 2A and EDD Part II Table 1-2/1-3 (`RA_M2 = 0.0°` for Position I down, `SP_M2 = 0`, `CP_M2 = 1`, `SY_M2 = 0`, `CY_M2 = 1`). Implements Eqs. 5.5.2–5.5.6 + 4.4.85–87, with `chi_Z` clamped to ±45° (§4.4.2.2) and ±180° wrap-around in the minor loop and gimbal-to-body transform.
- **§5.2 / Part II Table 1-1 rates and limits:** `MSLIM1` (0.6°/s roll) and `MSLIM2` (0.4°/s pitch/yaw) activate at T4+0; at T4+BN_5 (= 15 s) the minor loop drops from 25 Hz to 10 Hz, orbital guidance and MLS run at 1 Hz (`N = 10`), and DAC ladder rate limit switches to `MSK5` (0.24°/minor = 2.4°/s).
- **§5.4 Scarborough predict-correct** navigation at 8-s cycles from T4+BN_5 (= T4+15 s, cited from EDD Part II Table 1-1 at II-1-19). Gravity uses the full S34/P34 zonal harmonics (§5.4.2.1). Position extrapolation runs at 1 Hz per Eq. 5.4.1 and drives `R_S_bar_m` after handoff. Drag (§5.4.2.2 PRA-63 atmosphere) is deferred.
- See [`docs/LVDC_ORBITAL_MODE_AUDIT.md`](docs/LVDC_ORBITAL_MODE_AUDIT.md) for the EDD §5 orbital-mode audit and verification table.
- **§5.5.5 Spacecraft Control** (DI9) is wired end-to-end: `BatchConfig::DI9_window_start_sec/_end_sec` → `ExternalInputs_saturn_ib_stack::bDI9_SCControlOfSaturn` → LVDC. Rising edge snapshots and holds (MC27 bit 12); falling edge selects §5.5.5.1 Inertial Hold After S/C Control (bit 17) or §5.5.5.2 Track Local Reference After S/C Control (bit 16) based on the nominal timeline row. §5.5.5.2 reconstructs α_LH from the released θ via Eqs. 5.5.8–5.5.12.

Fidelity probe against TM-X-62831 Table 8 "Orbital Flight Listing" first row (post-cutoff checkpoint at flight time 624.63 s, ~10 s after SECO, sim_t 924.63):

| Quantity | TMX Table 8 | Simulation | Residual |
|---|---:|---:|---:|
| Fischer altitude | 227,951 m | 227,782 m | −169 m |
| Radius magnitude \|Xe\| | 6,600,287 m | 6,600,120 m | −167 m |

Residuals are consistent with the SECO precision floor (`memory/project_lvdc_precision_floor.md`). Phase D's Scarborough integrator is 3rd-order non-symplectic and carries a secular ~0.18 m/s radial drift on a 228 km near-circular orbit; over 10 min of orbital propagation this contributes an additional ~100 m. Extending the regression scenario to cover later Table 8 rows (flight time 1330 s and beyond needs sim_t ≥ 1630) is future work.

**Deferred EDD §5 pieces:** §5.4.2.2 drag + PRA-63 atmosphere; §5.5.6 Guidance Reference Failure hardware path (D04/D06 + MC27 bit 15); §5.5.7 DCS commanded functions; §5.6 Telemetry acquisition / loss.

## Build

You need CMake 3.16+, a C++17 compiler, git, and network access for the first configure.

```bash
cmake -S . -B build
cmake --build build -j
```

The first configure clones Virtual AGC at a pinned commit into `third_party/virtualagc/` and applies the patches in `third_party/virtualagc-patches/`.

(The legacy `apolloa` GUI target is still present under `BUILD_GUI=ON` for compatibility and requires OpenGL + GLUT: `apt install freeglut3-dev` on Ubuntu. New development happens in DSKY-matic; pass `-DBUILD_GUI=OFF` here when building just the library + `batch_sim`.)

## Run the batch simulation

```bash
cd data

# Headless: TM-X-62831 launch profile, through insertion and
# the first ~7 min of orbital mode (EDD §5).
../build/batch_sim examples/AS-205-tm-x-62831.json --run-time 1330 --final final.json --csv results.csv
```

See [docs/batch_sim.md](docs/batch_sim.md) and [docs/apolloa_gui.md](docs/apolloa_gui.md).

## Test

```bash
ctest --test-dir build --output-on-failure
```

`tests/gui/run_scenario.py` runs a scripted launch through the panel under Xvfb and takes about 8 minutes. Build its helper first with `cmake --build build --target xclick`.

## Architecture at a glance

The engine is split into two static libraries so that the launch-vehicle
simulation is usable without a CMC in the loop:

```
  ┌───────────────────────────────────────────────────────────────┐
  │                   saturnib  (no yaAGC)                         │
  │                                                                │
  │  ┌────────────────────┐   ┌───────────────────────────────┐   │
  │  │  Obliq-2 plant     │   │  LVDC guidance (modular C).   │   │
  │  │  (vehicle dyn,     │◄──┤  lib_SaturnIBObliq/           │   │
  │  │   S-IB & S-IVB     │   │  native-snapshots/             │   │
  │  │   stages, aero,    │   │    lvda-lvdc-rewrite/          │   │
  │  │   engines)         │   │  (legacy golden snapshot:      │   │
  │  │                    │   │   .../lvda-lvdc-legacy/)       │   │
  │  │                    │   └───────────────────────────────┘   │
  │  │                    │                                       │
  │  │ lib_SaturnIBObliq/ │   ┌───────────────────────────────┐   │
  │  │ plant/generated/   │   │  SaturnIBStack (plant + IMU   │   │
  │  │ saturn_ib_stack.c  │◄──┤  physics + FDAI state).       │   │
  │  └────────────────────┘   │  AGC coupling via virtual     │   │
  │                           │  IAgcBridge hooks.            │   │
  │                           │  src/sim/SaturnIBStack.cpp    │   │
  │                           └───────────────┬───────────────┘   │
  └───────────────────────────────────────────┼───────────────────┘
                                              │ hooks (null-impl default)
  ┌───────────────────────────────────────────┼───────────────────┐
  │             saturnib_cmc  (links yaAGC)   ▼                   │
  │                                                                │
  │  ┌──────────────────────────────────────────────────────────┐ │
  │  │  SaturnIBAgcBridge  (inherits SaturnIBStack, overrides   │ │
  │  │  the AGC hooks).  Owns agc_t*, uplink queue, downlink,   │ │
  │  │  PIPA/CDU injection, ISS turn-on + NO ATT sequencing,    │ │
  │  │  and the extern "C" yaAGC channel callbacks.             │ │
  │  │  src/cmc/SaturnIBAgcBridge.cpp                           │ │
  │  └──────────────────────────────┬───────────────────────────┘ │
  │                                 │                              │
  │                                 ▼                              │
  │                     ┌───────────────────────────┐              │
  │                     │  Virtual AGC (yaAGC)      │              │
  │                     │  third_party/virtualagc/  │              │
  │                     │  Colossus 249 ROM         │              │
  │                     └───────────────────────────┘              │
  └────────────────────────────────────────────────────────────────┘
                 │                                 │
                 ▼                                 ▼
    ┌────────────────────────┐          ┌────────────────────────┐
    │   batch_sim            │          │   apolloa              │
    │   src/batch/main.cpp   │          │   src/gui/apolloa_main │
    │   links: saturnib      │          │   links: saturnib +    │
    │                        │          │          saturnib_cmc  │
    │  - headless            │          │  - DSKY + FDAI panel   │
    │  - JSON scenario in    │          │  - wall-clock pace     │
    │  - final.json + CSV    │          │  - OpenGL/GLUT         │
    │  - plant-only; no AGC  │          │  - interactive run     │
    │  - deterministic       │          │                        │
    └────────────────────────┘          └────────────────────────┘
```

`batch_sim` links `saturnib` only and never instantiates a CMC — the AGC
hook points degrade to no-ops through the default `NullAgcBridge`.
`apolloa` links both libraries; `SaturnStartupHelper` constructs a
`SaturnIBAgcBridge` which attaches itself as the active `IAgcBridge` and
is the `SimModel` registered with the clock.  The vehicle and LVDC paths
in both programs are byte-for-byte identical; only the AGC layer differs.

The `saturnib` library is itself a composition: the Obliq-2 model (`model/saturn_ib_stack.json`) is cross-compiled to C by an external tool and lives under `lib_SaturnIBObliq/plant/generated/`, except for `LVDA_LVDC` which is replaced by the modular C rewrite in `lib_SaturnIBObliq/native-snapshots/lvda-lvdc-rewrite/` (default; set `-DLVDC_USE_REWRITE=OFF` to link the legacy hand-edited golden under `lib_SaturnIBObliq/native-snapshots/lvda-lvdc-legacy/`). See [`lib_SaturnIBObliq/README.md`](lib_SaturnIBObliq/README.md) for the regeneration workflow.

## Project layout

| Path | Contents |
|------|----------|
| `src/sim/` | Vehicle systems: `SaturnIBStack` (plant + IMU physics + FDAI), Obliq plant adapter, `IAgcBridge` hook interface |
| `src/cmc/` | Saturn IU ↔ CSM AGC bridge: `SaturnIBAgcBridge`, `UplinkMessage`, yaAGC channel handlers, `SaturnStartupHelper` |
| `src/support/` | Vectors, quaternions, dates, the simulation clock, logging |
| `src/batch/`, `src/gui/` | The two programs |
| `lib_SaturnIBObliq/` | Generated plant and hand-edited LVDC ([details](lib_SaturnIBObliq/README.md)) |
| `model/` | Obliq-2 models and AS-205 reference tables; `provenance/` has the original Simulink model and its reference run |
| `data/` | Runtime files: ROM, pad loads, downlink tables, panel layout, textures, example inputs |
| `reference/` | [Source documents and their OCR text](reference/README.md) |
| `docs/` | [User docs and engineering notes](docs/README.md) |
| `tests/` | Batch regression scripts and the GUI scenario |
| `third_party/` | Bundled libraries, Virtual AGC patches |
| `build/` | Your build output (not tracked) |

A few things are worth calling out explicitly:

**`src/sim/SaturnIBStack.{h,cpp}`** owns the plant tick, the IMU physics (coarse/fine align, CDU accumulators) and the FDAI state.  It knows nothing about yaAGC — AGC coupling goes through the `IAgcBridge` hook interface (`src/sim/IAgcBridge.h`), whose default implementation is a no-op.

**`src/cmc/SaturnIBAgcBridge.{h,cpp}`** inherits from `SaturnIBStack` and implements the AGC bridge: PAD-load and state-vector uplink scheduling, PIPA injection, CDU drive, ISS turn-on + NO ATT lamp tracking, the GRR/liftoff discrete, and the DSKY downlink buffer.  All Apollo 7 launch choreography in the interactive run (`NO ATT` extinguish at T−90, state-vector uplink at T−135, P01→P02 transition, liftoff discrete at T+300) is driven from here.  This translation unit is the only place that includes `<agc_engine.h>` and references yaAGC symbols; the `extern "C"` yaAGC channel callbacks live alongside it.

**`lib_SaturnIBObliq/plant/generated/saturn_ib_stack.c`** is the compiled vehicle dynamics. The model covers both Saturn stages (H-1 cluster + J-2), aerodynamics, mass flow and center-of-mass migration, the ST-124M stable platform, and the LVDC major loop. The file is regenerated from `model/saturn_ib_stack.json` by an external Obliq-2 tool and is not edited by hand.

**`lib_SaturnIBObliq/native-snapshots/lvda-lvdc-rewrite/`** is the active LVDC guidance computer — a modular C rewrite of `LVDA_LVDC` split across per-section translation units (`lvdc_nav.c`, `lvdc_igm*.c`, `lvdc_hsl.c`, `lvdc_moverf.c`, `lvdc_timebase.c`, `lvdc_chi_to_psi.c`, `lvdc_minor_loop.c`, `lvdc_dac.c`, `lvdc_preigm.c`, …). Each module carries EDD / TM citations in block comments and has a per-module smoke test under `tests/`. The legacy hand-edited golden lives in `.../lvda-lvdc-legacy/LVDA_LVDC.c` and is kept for A/B comparison; link it by configuring with `-DLVDC_USE_REWRITE=OFF`. The regenerated companion at `lib_SaturnIBObliq/plant/generated/LVDA_LVDC.c` is kept for diffing but is not linked.

**`model/provenance/`** holds the pre-Obliq lineage: the original Simulink `.mdl` and a 1000-s reference CSV / final-state JSON. The current build does not read these, but they are the historical baseline every current result is measured against.

**`reference/`** contains the NASA and IBM source documents the model is built from (TM-X-62831 and the seven-volume LVDC-EDD), plus their machine-extracted markdown / HTML for grep-friendly access. See [`docs/MODEL_REFERENCES.md`](docs/MODEL_REFERENCES.md) for the full scope-and-sources tour.

`model/stable_member_control.json` is an Obliq-2 model of the IMU stable member. It is not used by the build yet: the IMU is modeled in `src/sim/SaturnIBStack.cpp`.

## License

Copyright (c) 2026, Riley Rainey. Licensed under the GNU General Public License, version 3 only (GPL-3.0-only): see [LICENSE](LICENSE). Third-party components are listed in [THIRD_PARTY.md](THIRD_PARTY.md).
