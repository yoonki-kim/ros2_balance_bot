#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef enum {
    BAL_STATE_DISARMED = 0,
    BAL_STATE_CALIBRATING,
    BAL_STATE_WAIT_UPRIGHT,
    BAL_STATE_BALANCING,
    BAL_STATE_FALLEN,
    BAL_STATE_MANUAL_TEST,
} balance_state_t;

typedef struct {
    float angle_kp;        /* Upright proportional gain (%/deg) */
    float angle_kd;        /* Upright derivative gain (%/dps) */
    float vel_kp;          /* Velocity outer-loop P gain (deg/(m/s)) */
    float vel_ki;          /* Velocity outer-loop I gain (deg/m) */
    float turn_kd;         /* Yaw damping gain (%/dps) */
    float pitch_offset;    /* Mechanical equilibrium offset (deg) */
    float max_tilt_deg;    /* Max velocity-loop target tilt (deg) */
    float fall_angle_deg;  /* Safety cutoff angle from upright (deg) */
    float comp_alpha;      /* Complementary filter coefficient (0.90..0.999) */
    float wheel_dia_mm;    /* Wheel diameter in mm (default 68.0) */
    uint16_t pwm_deadzone; /* Deadzone compensation in 10-bit ticks (0..400) */
    uint8_t imu_axis;      /* 0 = Y-axis pitch, 1 = X-axis pitch */
    int8_t imu_sign;       /* +1 or -1 */
    int8_t m2_sign;        /* +1 or -1 */
    int8_t m4_sign;        /* +1 or -1 */
} balance_params_t;

typedef struct {
    balance_state_t state;
    bool imu_ok;
    float pitch_deg;
    float target_pitch_deg;
    float pitch_rate_dps;
    float yaw_rate_dps;
    float accel_g[3];
    float gyro_dps[3];
    float speed_m2_ms;
    float speed_m4_ms;
    int enc_m2;
    int enc_m4;
    float pwm_m2_pct;
    float pwm_m4_pct;
    uint32_t loop_us;
} balance_telemetry_t;

esp_err_t BalanceCtrl_Init(void);
void BalanceCtrl_Arm(void);
void BalanceCtrl_Disarm(void);
void BalanceCtrl_ForceDisarm(void);
void BalanceCtrl_RequestCalibrate(void);
void BalanceCtrl_SetZeroPitch(void);
void BalanceCtrl_SetDriveCmd(float vel_ms, float turn_pct);
esp_err_t BalanceCtrl_ManualTest(float m2_pct, float m4_pct, uint32_t duration_ms);

void BalanceCtrl_GetParams(balance_params_t *out);
void BalanceCtrl_SetParams(const balance_params_t *in);
void BalanceCtrl_GetDefaultParams(balance_params_t *out);
esp_err_t BalanceCtrl_SaveParamsNVS(void);
esp_err_t BalanceCtrl_ResetParamsNVS(void);

void BalanceCtrl_GetTelemetry(balance_telemetry_t *out);
const char *BalanceCtrl_StateToStr(balance_state_t st);

#ifdef __cplusplus
}
#endif
