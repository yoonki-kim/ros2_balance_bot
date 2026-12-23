#include "balance_imu.h"

#include <math.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "i2c_master.h"
#include "inv_imu_driver.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "BAL_IMU";

#define BAL_IMU_ACCEL_FSR_G     4.0f
#define BAL_IMU_GYRO_FSR_DPS    500.0f
#define BAL_IMU_RAW_SCALE       32768.0f
#define BAL_IMU_I2C_RETRIES     3

static struct inv_imu_device s_imu_dev;
static struct inv_imu_serif  s_serif;
static bool s_imu_initialized = false;

static float s_gyro_bias_dps[3] = {0.0f, 0.0f, 0.0f};
static balance_imu_axis_t s_axis = BAL_IMU_AXIS_Y;
static int8_t s_sign = 1;
static float s_alpha = 0.988f;
static float s_pitch_deg = 0.0f;

static float calc_accel_pitch_deg(const float accel_g[3], balance_imu_axis_t axis, int8_t sign)
{
    float angle_rad = 0.0f;
    if (axis == BAL_IMU_AXIS_Y) {
        angle_rad = atan2f(-accel_g[0], accel_g[2]);
    } else {
        angle_rad = atan2f(accel_g[1], accel_g[2]);
    }
    return angle_rad * (180.0f / (float)M_PI) * (float)sign;
}

static int bal_imu_read_reg(struct inv_imu_serif *serif, uint8_t reg, uint8_t *rbuffer, uint32_t rlen)
{
    (void)serif;
    if (rlen > UINT16_MAX) {
        return -1;
    }

    for (int retry = 0; retry < BAL_IMU_I2C_RETRIES; retry++) {
        if (I2C_Master_Read(BAL_IMU_I2C_ADDR, reg, (uint16_t)rlen, rbuffer) == ESP_OK) {
            return 0;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return -1;
}

static int bal_imu_write_reg(struct inv_imu_serif *serif, uint8_t reg, const uint8_t *wbuffer, uint32_t wlen)
{
    (void)serif;
    if (wlen > UINT16_MAX) {
        return -1;
    }

    for (int retry = 0; retry < BAL_IMU_I2C_RETRIES; retry++) {
        if (I2C_Master_Write(BAL_IMU_I2C_ADDR, reg, (uint16_t)wlen, (uint8_t *)wbuffer) == ESP_OK) {
            return 0;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return -1;
}

/* Weak hooks required by inv_imu driver; avoids duplicate symbols if legacy icm42670p is linked */
__attribute__((weak)) void inv_imu_sleep_us(uint32_t us)
{
    usleep(us);
}

__attribute__((weak)) uint64_t inv_imu_get_time_us(void)
{
    return (uint64_t)esp_timer_get_time();
}

esp_err_t BalanceImu_Init(void)
{
    I2C_Master_Init();

    memset(&s_serif, 0, sizeof(s_serif));
    s_serif.context    = NULL;
    s_serif.read_reg   = bal_imu_read_reg;
    s_serif.write_reg  = bal_imu_write_reg;
    s_serif.max_read   = 1024;
    s_serif.max_write  = 1024;
    s_serif.serif_type = UI_I2C;

    int rc = inv_imu_init(&s_imu_dev, &s_serif, NULL);
    if (rc != INV_ERROR_SUCCESS) {
        ESP_LOGE(TAG, "inv_imu_init failed (rc=%d)", rc);
        return ESP_FAIL;
    }

    uint8_t who_am_i = 0;
    rc = inv_imu_get_who_am_i(&s_imu_dev, &who_am_i);
    if (rc != INV_ERROR_SUCCESS) {
        ESP_LOGE(TAG, "Failed to read WHO_AM_I (rc=%d)", rc);
        return ESP_FAIL;
    }
    if (who_am_i != ICM_WHOAMI) {
        ESP_LOGE(TAG, "Unexpected WHO_AM_I: read 0x%02X, expected 0x%02X", who_am_i, ICM_WHOAMI);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "ICM-42670-P detected (WHO_AM_I=0x%02X)", who_am_i);

    /* Disable FIFO so direct 12-byte register burst always returns latest sample */
    rc |= inv_imu_configure_fifo(&s_imu_dev, INV_IMU_FIFO_DISABLED);

    /* Configure FSR, ODR, low-noise mode and 53Hz hardware anti-aliasing LPF */
    rc |= inv_imu_set_accel_fsr(&s_imu_dev, ACCEL_CONFIG0_FS_SEL_4g);
    rc |= inv_imu_set_gyro_fsr(&s_imu_dev, GYRO_CONFIG0_FS_SEL_500dps);
    rc |= inv_imu_set_accel_frequency(&s_imu_dev, ACCEL_CONFIG0_ODR_400_HZ);
    rc |= inv_imu_set_gyro_frequency(&s_imu_dev, GYRO_CONFIG0_ODR_400_HZ);
    rc |= inv_imu_set_accel_ln_bw(&s_imu_dev, ACCEL_CONFIG1_ACCEL_FILT_BW_53);
    rc |= inv_imu_set_gyro_ln_bw(&s_imu_dev, GYRO_CONFIG1_GYRO_FILT_BW_53);
    rc |= inv_imu_enable_accel_low_noise_mode(&s_imu_dev);
    rc |= inv_imu_enable_gyro_low_noise_mode(&s_imu_dev);

    if (rc != INV_ERROR_SUCCESS) {
        ESP_LOGE(TAG, "Failed to configure ICM-42670-P (rc=%d)", rc);
        return ESP_FAIL;
    }

    /* Wait for gyroscope startup (GYR_STARTUP_TIME_US = 70 ms) */
    vTaskDelay(pdMS_TO_TICKS(100));

    s_imu_initialized = true;

    /* Seed complementary filter angle from initial accelerometer reading */
    balance_imu_data_t sample = {0};
    if (BalanceImu_ReadSample(&sample) == ESP_OK) {
        s_pitch_deg = calc_accel_pitch_deg(sample.accel_g, s_axis, s_sign);
        ESP_LOGI(TAG, "Initial pitch seeded from accel: %.2f deg", s_pitch_deg);
    }

    return ESP_OK;
}

esp_err_t BalanceImu_ReadSample(balance_imu_data_t *out)
{
    if (out == NULL || !s_imu_initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    uint8_t raw_buf[12] = {0};
    int rc = inv_imu_read_reg(&s_imu_dev, ACCEL_DATA_X1, sizeof(raw_buf), raw_buf);
    if (rc != INV_ERROR_SUCCESS) {
        out->valid = false;
        return ESP_FAIL;
    }

    int16_t raw_a[3];
    int16_t raw_g[3];
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[0],  &raw_a[0]);
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[2],  &raw_a[1]);
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[4],  &raw_a[2]);
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[6],  &raw_g[0]);
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[8],  &raw_g[1]);
    format_s16_data(s_imu_dev.endianness_data, &raw_buf[10], &raw_g[2]);

    const float accel_scale = BAL_IMU_ACCEL_FSR_G / BAL_IMU_RAW_SCALE;
    const float gyro_scale  = BAL_IMU_GYRO_FSR_DPS / BAL_IMU_RAW_SCALE;

    for (int i = 0; i < 3; i++) {
        out->accel_g[i]  = (float)raw_a[i] * accel_scale;
        out->gyro_dps[i] = (float)raw_g[i] * gyro_scale - s_gyro_bias_dps[i];
    }
    out->valid = true;
    return ESP_OK;
}

esp_err_t BalanceImu_CalibrateGyro(int num_samples, int sample_delay_ms)
{
    if (!s_imu_initialized || num_samples <= 0) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Reset bias before accumulating raw gyro readings */
    s_gyro_bias_dps[0] = 0.0f;
    s_gyro_bias_dps[1] = 0.0f;
    s_gyro_bias_dps[2] = 0.0f;

    float sum_g[3] = {0.0f, 0.0f, 0.0f};
    float sum_a[3] = {0.0f, 0.0f, 0.0f};
    int valid_cnt = 0;

    balance_imu_data_t sample = {0};
    for (int i = 0; i < num_samples; i++) {
        if (BalanceImu_ReadSample(&sample) == ESP_OK) {
            sum_g[0] += sample.gyro_dps[0];
            sum_g[1] += sample.gyro_dps[1];
            sum_g[2] += sample.gyro_dps[2];
            sum_a[0] += sample.accel_g[0];
            sum_a[1] += sample.accel_g[1];
            sum_a[2] += sample.accel_g[2];
            valid_cnt++;
        }
        if (sample_delay_ms > 0) {
            vTaskDelay(pdMS_TO_TICKS(sample_delay_ms));
        }
    }

    if (valid_cnt < num_samples / 2) {
        ESP_LOGE(TAG, "Gyro calibration failed: only %d/%d valid samples", valid_cnt, num_samples);
        return ESP_FAIL;
    }

    for (int i = 0; i < 3; i++) {
        s_gyro_bias_dps[i] = sum_g[i] / (float)valid_cnt;
        sum_a[i] /= (float)valid_cnt;
    }

    s_pitch_deg = calc_accel_pitch_deg(sum_a, s_axis, s_sign);
    ESP_LOGI(TAG, "Gyro bias calibrated (%d samples): [%.3f, %.3f, %.3f] dps | pitch=%.2f deg",
             valid_cnt, s_gyro_bias_dps[0], s_gyro_bias_dps[1], s_gyro_bias_dps[2], s_pitch_deg);
    return ESP_OK;
}

void BalanceImu_SetFilterConfig(balance_imu_axis_t axis, int8_t sign, float comp_alpha)
{
    if (axis != BAL_IMU_AXIS_Y && axis != BAL_IMU_AXIS_X) {
        axis = BAL_IMU_AXIS_Y;
    }
    if (sign >= 0) {
        sign = 1;
    } else {
        sign = -1;
    }
    if (comp_alpha < 0.90f) comp_alpha = 0.90f;
    if (comp_alpha > 0.999f) comp_alpha = 0.999f;

    s_axis  = axis;
    s_sign  = sign;
    s_alpha = comp_alpha;
}

void BalanceImu_ResetAngle(float init_pitch_deg)
{
    s_pitch_deg = init_pitch_deg;
}

void BalanceImu_UpdateFilter(balance_imu_data_t *sample, float dt_s)
{
    if (sample == NULL || !sample->valid) {
        return;
    }
    if (dt_s <= 0.0f || dt_s > 0.1f) {
        dt_s = 0.005f;
    }

    float accel_pitch = calc_accel_pitch_deg(sample->accel_g, s_axis, s_sign);
    float gyro_rate = (s_axis == BAL_IMU_AXIS_Y) ? sample->gyro_dps[1] : sample->gyro_dps[0];
    gyro_rate *= (float)s_sign;

    s_pitch_deg = s_alpha * (s_pitch_deg + gyro_rate * dt_s) + (1.0f - s_alpha) * accel_pitch;

    sample->pitch_deg      = s_pitch_deg;
    sample->pitch_rate_dps = gyro_rate;
    sample->yaw_rate_dps   = sample->gyro_dps[2];
}

void BalanceImu_GetGyroBias(float bias_dps[3])
{
    if (bias_dps == NULL) {
        return;
    }
    bias_dps[0] = s_gyro_bias_dps[0];
    bias_dps[1] = s_gyro_bias_dps[1];
    bias_dps[2] = s_gyro_bias_dps[2];
}
