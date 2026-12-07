/*
 * lvdc_chi_to_psi.c — gimbal-to-body attitude-error transform
 * (EDD §8.3.2 + Eq. 8.2.2).
 */

#include "lvdc_chi_to_psi.h"

#include <math.h>

/* Wrap an angle difference in radians into [-pi, +pi] to match LVDC
 * two's-complement pirad arithmetic across the +/-180 deg seam. */
static double wrap_pi(double rad) {
    while (rad >  M_PI) rad -= 2.0 * M_PI;
    while (rad < -M_PI) rad += 2.0 * M_PI;
    return rad;
}

void lvdc_chi_to_psi_transform(const double chi_prime_rad[3],
                               const double theta_prime_rad[3],
                               double psi_rad_out[3]) {
    /* Platform-frame attitude error (EDD Eq. 8.2.2, Delta terms).
     * Wrapped to [-pi, +pi] so orbital pitch crossing +/-180 deg
     * produces the true small error rather than a +/-360 deg spike. */
    const double raw_dX = theta_prime_rad[0] - chi_prime_rad[0];
    const double raw_dY = theta_prime_rad[1] - chi_prime_rad[1];
    const double raw_dZ = theta_prime_rad[2] - chi_prime_rad[2];
    const double dX = wrap_pi(raw_dX);
    const double dY = wrap_pi(raw_dY);
    const double dZ = wrap_pi(raw_dZ);

    /* Predicted average roll and yaw angles (EDD Eqs. 8.3.3, 8.3.4).
     * Keep the exact 0.5 * (chi' + theta') expression when not straddling
     * the +/-pi seam for boost bit-identity; use chi' + 0.5 * dX across
     * the seam so the midpoint stays on the shortest arc. */
    const double theta_xa = (fabs(raw_dX) > M_PI)
        ? wrap_pi(chi_prime_rad[0] + 0.5 * dX)
        : 0.5 * (chi_prime_rad[0] + theta_prime_rad[0]);
    const double theta_za = (fabs(raw_dZ) > M_PI)
        ? wrap_pi(chi_prime_rad[2] + 0.5 * dZ)
        : 0.5 * (chi_prime_rad[2] + theta_prime_rad[2]);

    const double sin_xa = sin(theta_xa);
    const double cos_xa = cos(theta_xa);
    const double sin_za = sin(theta_za);
    const double cos_za = cos(theta_za);

    /* Transform coefficients (EDD Eqs. 8.3.5-8.3.10, with SF = 1
     * so the output stays in radians). The `lvdc_dac` stage applies
     * the Saturn V D/A LSB (0.0575 deg per spc_stnv_000130). */
    const double A1 = cos_xa * cos_za;  /* Eq. 8.3.5 */
    const double A2 = sin_xa;           /* Eq. 8.3.6 */
    const double A3 = sin_za;           /* Eq. 8.3.7 */
    const double A4 = sin_xa * cos_za;  /* Eq. 8.3.8 */
    const double A5 = cos_xa;           /* Eq. 8.3.9 */
    const double A6 = 1.0;              /* Eq. 8.3.10 */

    /* Body-frame attitude error (EDD Eq. 8.2.2 ROLL, PITCH, YAW). */
    psi_rad_out[0] = A6 * dX + A3 * dY;   /* ROLL  */
    psi_rad_out[1] = A1 * dY + A2 * dZ;   /* PITCH */
    psi_rad_out[2] = A5 * dZ - A4 * dY;   /* YAW   */
}
