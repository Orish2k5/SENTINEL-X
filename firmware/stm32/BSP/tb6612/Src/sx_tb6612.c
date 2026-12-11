#include "sx_tb6612.h"

#include <string.h>

/*
 * Run every off step even if an earlier one fails: the goal is to reach the
 * safest reachable state. Returns true only if all three steps succeeded.
 */
static bool sx_tb6612_off_sequence(sx_tb6612_t *motor)
{
    bool ok = true;

    if (!motor->io.set_standby(motor->io.context, false)) {
        ok = false;
    }
    if (!motor->io.set_pwm_permille(motor->io.context, 0u)) {
        ok = false;
    }
    if (!motor->io.set_inputs(motor->io.context, false, false)) {
        ok = false;
    }
    return ok;
}

bool sx_tb6612_init(sx_tb6612_t *motor, const sx_tb6612_io_t *io)
{
    if ((motor == NULL) || (io == NULL) || (io->set_standby == NULL) ||
        (io->set_inputs == NULL) || (io->set_pwm_permille == NULL)) {
        return false;
    }

    (void)memset(motor, 0, sizeof(*motor));
    motor->io = *io;
    motor->initialized = true;

    if (!sx_tb6612_off_sequence(motor)) {
        motor->faulted = true;
        return false;
    }
    return true;
}

bool sx_tb6612_force_off(sx_tb6612_t *motor)
{
    bool ok;

    if ((motor == NULL) || !motor->initialized) {
        return false;
    }
    ok = sx_tb6612_off_sequence(motor);
    if (!ok) {
        motor->faulted = true;
    }
    return ok;
}

bool sx_tb6612_set_forward_level(sx_tb6612_t *motor, uint16_t level_permille)
{
    if ((motor == NULL) || !motor->initialized) {
        return false;
    }
    if (level_permille > SX_TB6612_MAX_LEVEL_PERMILLE) {
        return false;
    }
    if (level_permille == 0u) {
        return sx_tb6612_force_off(motor);
    }
    if (motor->faulted) {
        /* A latched hardware fault must never re-enable the driver. */
        (void)sx_tb6612_off_sequence(motor);
        return false;
    }

    if (!motor->io.set_standby(motor->io.context, false) ||
        !motor->io.set_pwm_permille(motor->io.context, 0u) ||
        !motor->io.set_inputs(motor->io.context, true, false) ||
        !motor->io.set_pwm_permille(motor->io.context, level_permille) ||
        !motor->io.set_standby(motor->io.context, true)) {
        motor->faulted = true;
        (void)sx_tb6612_off_sequence(motor);
        return false;
    }
    return true;
}

bool sx_tb6612_is_faulted(const sx_tb6612_t *motor)
{
    return (motor == NULL) || motor->faulted;
}
