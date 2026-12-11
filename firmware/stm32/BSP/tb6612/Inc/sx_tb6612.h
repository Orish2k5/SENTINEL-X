#ifndef SX_TB6612_H
#define SX_TB6612_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Portable TB6612FNG channel-A driver (one direction, forward only).
 * All hardware access goes through callbacks so the safe ordering can be
 * unit tested on a host. See docs/docs_v0_2/TB6612_MOTOR.md.
 */

#define SX_TB6612_MAX_LEVEL_PERMILLE 1000u

typedef struct {
    void *context;
    bool (*set_standby)(void *context, bool enabled);   /* true = driver enabled (STBY high) */
    bool (*set_inputs)(void *context, bool ain1, bool ain2);
    bool (*set_pwm_permille)(void *context, uint16_t level_permille);
} sx_tb6612_io_t;

typedef struct {
    sx_tb6612_io_t io;
    bool initialized;
    bool faulted; /* Latched when any callback fails; cleared only by sx_tb6612_init(). */
} sx_tb6612_t;

/* Drives the motor to the safe state (STBY low, PWM 0, AIN1=AIN2=0). */
bool sx_tb6612_init(sx_tb6612_t *motor, const sx_tb6612_io_t *io);

/*
 * Safe sequence: STBY low -> PWM 0 -> AIN1=1/AIN2=0 -> PWM level -> STBY high.
 * level 0 is treated as force_off. level > 1000 is rejected without touching
 * the hardware. On any callback failure an emergency stop is attempted and the
 * driver latches a fault.
 */
bool sx_tb6612_set_forward_level(sx_tb6612_t *motor, uint16_t level_permille);

/* Always attempts the full off sequence, even when faulted. */
bool sx_tb6612_force_off(sx_tb6612_t *motor);

bool sx_tb6612_is_faulted(const sx_tb6612_t *motor);

#endif /* SX_TB6612_H */
