/**
 * Obliq-backed Saturn IB plant step (200 Hz).
 *
 * Default: full saturn_ib_stack with LVDA_LVDC segregated_atomic.
 * SaturnIBStack.cpp holds no plant internals; ExtIn/Out packing is in
 * SaturnIBStackAdapter.
 */
#pragma once

#include "SaturnIBExternalIO.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SaturnIBPlantObliq_tag SaturnIBPlantObliq;

SaturnIBPlantObliq * SaturnIBPlantObliq_create(double dt_sec);
void SaturnIBPlantObliq_destroy(SaturnIBPlantObliq *plant);

/** One plant step. Reads *in, writes *out (may also mutate plant state). */
void SaturnIBPlantObliq_step(
  SaturnIBPlantObliq *plant,
  const ExternalInputs_saturn_ib_stack *in,
  ExternalOutputs_saturn_ib_stack *out
);

const char * SaturnIBPlantObliq_error(const SaturnIBPlantObliq *plant);

/**
 * Fill IGM interface sample from live plant signals (Layer-1 allowlist).
 * Requires igm_trace.h (batch-sim). Returns 0 on success, -1 if unavailable.
 */
struct IgmTraceSample_tag;
int SaturnIBPlantObliq_fill_igm_trace(
  const SaturnIBPlantObliq *plant,
  double t_sec,
  struct IgmTraceSample_tag *out
);

/**
 * Fill LVDA/LVDC I/O trace sample from live plant state.
 * Captures the four legitimate boundary inputs (V_m_bar_mps,
 * Theta_deg, bLiftoff, bSIBPropellantSensorDry) and R_S_bar_m as
 * the golden nav output. Used by the lvdc-rewrite shadow-run test.
 * Returns 0 on success, -1 if unavailable.
 */
struct LvdcIoTraceSample_tag;
int SaturnIBPlantObliq_fill_lvdc_io_trace(
  const SaturnIBPlantObliq *plant,
  double t_sec,
  struct LvdcIoTraceSample_tag *out
);

/**
 * Read-only visual telemetry for 3D propulsion & staging rendering:
 *   - aps_mask: 6-bit instantaneous APS thruster on/off mask (S-IVB enabled):
 *       bit 0 (0x01): APS Module I (+Z) Thruster P  (radial pitch, force -Z)
 *       bit 1 (0x02): APS Module I (+Z) Thruster II (roll/yaw, force +Y)
 *       bit 2 (0x04): APS Module I (+Z) Thruster IV (roll/yaw, force -Y)
 *       bit 3 (0x08): APS Module III (-Z) Thruster P  (radial pitch, force +Z)
 *       bit 4 (0x10): APS Module III (-Z) Thruster II (roll/yaw, force +Y)
 *       bit 5 (0x20): APS Module III (-Z) Thruster IV (roll/yaw, force -Y)
 *   - aps_latched_mask: OR of aps_mask across all 200 Hz substeps since the
 *     last call with clear_latch != 0 (catches short DRM pulses between frames).
 */
typedef struct SaturnIBVisualTelemetry_tag {
  unsigned char aps_mask;
  unsigned char aps_latched_mask;
  int           bUllageMotorStart;
  int           bUllageJettison;
  int           bLesJettison;
  int           bSIVCutoff;
} SaturnIBVisualTelemetry;

int SaturnIBPlantObliq_fill_visual_telemetry(
  SaturnIBPlantObliq *plant,
  SaturnIBVisualTelemetry *out,
  int clear_latch
);

#ifdef __cplusplus
}
#endif
