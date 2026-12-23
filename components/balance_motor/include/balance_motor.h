#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "esp_err.h"

/* Hardware pin mapping (Yahboom YB-EET01-V1.0): ONLY M2 & M4 are active */
#define BAL_MOTOR_M2_PWMA_GPIO      16  /* M2B (Forward) */
#define BAL_MOTOR_M2_PWMB_GPIO      15  /* M2A (Reverse) */

#define BAL_MOTOR_M4_PWMA_GPIO      13  /* M4A (Forward) */
#define BAL_MOTOR_M4_PWMB_GPIO      14  /* M4B (Reverse) */

/* 10-bit LEDC PWM at 20 kHz (silent ultrasonic frequency) */
#define BAL_MOTOR_PWM_FREQ_HZ       20000
#define BAL_MOTOR_PWM_MAX_DUTY      1023

/* Mechanical geometry (confirmed: 68mm wheel diameter, 1040 counts/rev) */
#define BAL_ENCODER_COUNTS_PER_REV      1040.0f
#define BAL_DEFAULT_WHEEL_DIAMETER_MM   68.0f

/**
 * @brief Initialize LEDC PWM outputs for M2 & M4 and initialize M2/M4 PCNT encoders.
 *        M1 and M3 GPIOs are never initialized or touched.
 */
esp_err_t BalanceMotor_Init(void);

/**
 * @brief Configure runtime PWM deadzone (0..400 ticks out of 1023) and channel polarity signs.
 */
void BalanceMotor_SetConfig(uint16_t deadzone_ticks, int8_t m2_sign, int8_t m4_sign);

/**
 * @brief Drive M2 and M4 with continuous deadzone-compensated percent command (-100..+100%).
 */
void BalanceMotor_SetPercent(float m2_pct, float m4_pct);

/**
 * @brief Immediately coast both motors (all PWM duties set to 0).
 */
void BalanceMotor_Coast(void);

/**
 * @brief Immediately brake both motors (all PWM duties set to max).
 */
void BalanceMotor_Brake(void);

/**
 * @brief Read M2 cumulative encoder count with configured m2_sign applied.
 */
int BalanceMotor_GetEncoderM2(void);

/**
 * @brief Read M4 cumulative encoder count with configured m4_sign applied.
 */
int BalanceMotor_GetEncoderM4(void);

#ifdef __cplusplus
}
#endif
