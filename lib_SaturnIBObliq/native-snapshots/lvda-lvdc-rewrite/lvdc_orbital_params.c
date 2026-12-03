/*
 * lvdc_orbital_params.c — AS-205 orbital-mode preset factory.
 * See header for scope and EDD references.
 */

#include "lvdc_orbital_params.h"

#include <string.h>

lvdc_orbital_params_t lvdc_orbital_params_as205(void) {
    lvdc_orbital_params_t p;
    memset(&p, 0, sizeof(p));
    /* Phase A: no cited values yet. BN_5_sec stays zero so the
     * scheduler stub treats the boost-to-orbital switch as not
     * configured and does not advance. */
    return p;
}
