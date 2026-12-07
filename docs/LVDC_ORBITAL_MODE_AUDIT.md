# LVDC Orbital Guidance Audit and Fix (EDD §5)

This note documents the audit and fix of the post-cutoff orbital guidance bugs in the `lvda-lvdc-rewrite` module for AS-205 (Apollo 7).

## 1. Symptom

In simulation runs of `data/examples/AS-205-tm-x-62831.json`, the stack started a roll maneuver at `T4 + 20 s` (five seconds after `T4 + BN_5`). When the maneuver stopped near `sim_t = 1080 s` (`T4 + 165 s`), the ST-124M gimbal angles read:

| Gimbal | Angle |
|---|---:|
| Roll (`Theta_x`) | `+100.14 deg` |
| Pitch (`Theta_y`) | `-119.26 deg` |
| Yaw (`Theta_z`) | `+3.53 deg` |

With the CM ISS aligned to the Launch REFSMMAT (`+X_SM` downrange at `72 deg` azimuth, `+Z_SM` down), those angles mapped to CM Roll `280.0 deg` (`-80 deg` from heads-down), Pitch `330.7 deg`, and Yaw `+3.6 deg`.

## 2. Root Cause

### 2.1 Wrong `RA_M2` Roll Preset

In `lvdc_orbital_params.c`, Row 1 (`Track Local Reference` at `T4 + 20 s`) set `chi_X_deg = 100.0`, which copied the launch-pad Position I true heading (`pad_roll_L_deg = 100.0 deg`).

Per **EDD Part II Table 1-2** and **Table 1-3 (ORBITAL GUIDANCE)** (`reference/LVDC-EDD/chandra/satinstunitibm_7/satinstunitibm_7.md`, lines 870–874 and 1993–2034), Maneuver 2 ("Track local horizontal - posigrade, Position I down") uses:

- `SP_M2 = 0.0`, `CP_M2 = 1.0` (`alpha_IP = 0.0 deg`)
- `SY_M2 = 0.0`, `CY_M2 = 1.0` (`chi_z4 = 0.0 deg`)
- **`RA_M2 = 0.0 deg`** (`ROLLA = 0.0 deg` in Eq. 5.5.6)
- `TYP_M2 = -1.0` (Track Local Reference)

The ST-124M plumbline S-frame already aligns `+Z_S` to the `72 deg` launch azimuth at GRR. On the pad, Position I points to `100 deg` true heading, so `Theta_x = 72 - 100 = -28 deg`. The ascent roll program rolls `chi_x` from `-28 deg` to `0.0 deg` in the first 40 seconds of flight, which puts Position I down. Commanding `chi_X_deg = 100.0` at `T4 + 20 s` rolled the vehicle `100 deg` off Position I down.

The §5.5.3 pitch and yaw equations (Eqs. 5.5.2–5.5.5 and 4.4.85–4.4.87) were correct. At `sim_t = 1080 s`, the vehicle is `29.5 deg` downrange, so local horizontal sits at `Theta_y = -119.55 deg` (`CM Pitch = 330.5 deg`) and advances at orbital rate (`-0.067 deg/s`).

### 2.2 Secondary EDD §5 and Part II Table 1-1 Discrepancies

The audit also found four dispatcher and pipeline discrepancies against EDD §5 and Part II Table 1-1:

1. **§5.5.1 `chi`-Freeze (`LVDA_LVDC.c`):** At `T4 + 0`, the code captured the last boost IGM command (`g_chi_igm_rad`) instead of the measured ST-124M gimbal angles (`Theta_deg`), and did not snap minor-loop `chi'`. This caused a `+1.3 deg` yaw drift during the 20-second `chi`-Freeze window.
2. **Orbital rates and limits (`LVDA_LVDC.c`, `lvdc_orbital_params.{h,c}`):**
   - At `T4 + 0`, attitude command rate limits stayed at `1.0 deg/s` instead of switching to `MSLIM1 = 0.6 deg/s` (roll) and `MSLIM2 = 0.4 deg/s` (pitch/yaw).
   - At `T4 + BN_5` (`15.0 s`), the minor loop stayed at 25 Hz (`40 ms`) with boost BML cadence (`1.6 s`, `N = 40`) instead of switching to 10 Hz (`100 ms`), 1 Hz guidance/MLS (`N = 10`, `MS25DT`), and DAC ladder rate limit `MSK5 = 0.24 deg/minor` (`2.4 deg/s`).
   - `passes.guidance_1hz` was ignored and orbital guidance ran at 100 Hz.
3. **Orbital nav publication (`LVDA_LVDC.c`):** Boost navigation kept updating after `T4 + BN_5` and continued to drive `outputs.R_S_bar_m` instead of `g_orbital_nav.R_OG`.
4. **`±180 deg` wrap-around (`lvdc_minor_loop.c`, `lvdc_chi_to_psi.c`):** `chi_y` from `atan2` wraps from `-180 deg` to `+180 deg` near `90 deg` downrange (`sim_t ≈ 1990 s`). Unwrapped differences `(chi - chi')` and `(theta' - chi')` would command a `360 deg` slew at that seam.

## 3. Fixes Applied

- `lvdc_orbital_params.{h,c}`: Set `timeline[1].chi_X_deg = 0.0` (`RA_M2`), fixed the `chi_Y_deg` comment, and added the Part II Table 1-1 orbital rate and cadence fields.
- `lvdc_minor_loop.{h,c}`: Added `lvdc_minor_loop_set_chi_prime()` and wrapped `(chi - chi')` and `chi'` to `(-pi, +pi]`.
- `lvdc_chi_to_psi.c`: Wrapped `(theta' - chi')` to `[-pi, +pi]` and kept exact boost arithmetic when `|theta' - chi'| <= pi`.
- `LVDA_LVDC.c`: Wired §5.5.1 gimbal-angle `chi`-Freeze, `MSLIM1/2` at `T4 + 0`, 10 Hz minor loop / 1 Hz MLS (`N = 10`) / `MSK5` at `T4 + BN_5`, orbital nav handoff on `R_S_bar_m`, and §5.5.5.1 Eq. 5.5.7 minor-loop snap.
- Unit tests: Added assertions in `test_orbital_timeline_smoke.c`, `test_output_pipeline_smoke.c`, and `test_chi_to_psi_smoke.c`.
- Baselines: Updated the `tm-x-62831` (`1330 s`) hash in `tests/baselines/batch_csv.sha256`. The `nominal` (`800 s`) hash did not change.

## 4. Verification

- Full build completes with zero compiler warnings.
- `ctest --output-on-failure`: **25/25 tests pass**.
- Pre-SECO rows (`sim_t <= 914 s`) in `AS-205-tm-x-62831.json` are bit-for-bit identical (0 diffs).
- Extended AS-205 run to `sim_t = 2200 s` confirms steady Position I down (`Theta_x ≈ 0 deg`, CM Roll `≈ 180 deg`), clean local-horizontal tracking, and a smooth crossing of the `Theta_y = -180 deg / +180 deg` seam between `t = 1980 s` and `t = 2000 s`:

| Sim `t` | ST-124M `(Theta_x, Theta_y, Theta_z)` | CM ISS `(Roll, Pitch, Yaw)` | Elev vs LH |
|---:|---|---|---:|
| 915 s | `(-0.08, -104.97, +3.14) deg` | `(179.8, 345.0, +3.2) deg` | `+3.43 deg` |
| 935 s | `(+0.03, -104.32, +2.73) deg` | `(179.9, 345.7, +2.8) deg` | `+5.39 deg` |
| 960 s | `(-0.18, -111.23, +2.80) deg` | `(179.7, 338.7, +2.9) deg` | `+0.17 deg` |
| 1200 s | `(-0.52, -127.61, +2.48) deg` | `(179.4, 322.4, +2.6) deg` | `+0.01 deg` |
| 1980 s | `(-0.27, -179.85, -0.22) deg` | `(179.7, 270.1, 359.9) deg` | `+0.42 deg` |
| 2000 s | `(-0.15, +179.11, -0.61) deg` | `(179.9, 269.1, 359.6) deg` | `+0.71 deg` |
