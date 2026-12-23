#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define BAL_IMU_I2C_ADDR    0x68
#define BAL_IMU_INT_GPIO    41

typedef enum {
    BAL_IMU_AXIS_Y = 0, /**< Pitch rotates around Y axis: atan2(-ax, az), gyro_y */
    BAL_IMU_AXIS_X = 1, /**< Pitch rotates around X axis: atan2(ay, az),  gyro_x */
} balance_imu_axis_t;

typedef struct {
    float accel_g[3];
    float gyro_dps[3];
    float pitch_deg;
    float pitch_rate_dps;
    float yaw_rate_dps;
    bool valid;
} balance_imu_data_t;

/**
 * @brief Initialize I2C0 and ICM-42670-P IMU for low-latency 200Hz balancing.
 *        Does not run a fatal self-test so minor vibration at boot never kills IMU.
 */
esp_err_t BalanceImu_Init(void);

/**
 * @brief Burst-read 12 bytes (accel + gyro) from IMU registers and apply gyro bias.
 */
esp_err_t BalanceImu_ReadSample(balance_imu_data_t *out);

/**
 * @brief Stationary gyroscope bias calibration (averages num_samples samples).
 *        Resets complementary filter pitch angle to current accelerometer angle.
 */
esp_err_t BalanceImu_CalibrateGyro(int num_samples, int sample_delay_ms);

/**
 * @brief Configure pitch axis, sign (+1/-1), and complementary filter alpha (0.90..0.999).
 */
void BalanceImu_SetFilterConfig(balance_imu_axis_t axis, int8_t sign, float comp_alpha);

/**
 * @brief Reset complementary filter pitch estimate to a specified angle (degrees).
 */
void BalanceImu_ResetAngle(float init_pitch_deg);

/**
 * @brief Update complementary filter with a new IMU sample and elapsed time dt_s.
 */
void BalanceImu_UpdateFilter(balance_imu_data_t *sample, float dt_s);

/**
 * @brief Read current calibrated gyroscope bias in deg/s.
 */
void BalanceImu_GetGyroBias(float bias_dps[3]);

#ifdef __cplusplus
}
#endif
