#include "balance_ctrl.h"
#include "balance_nvs.h"

#include <math.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "balance_imu.h"
#include "balance_motor.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const char *TAG = "BAL_CTRL";

#define BAL_LOOP_PERIOD_MS          5       /* 200 Hz inner loop */
#define BAL_VEL_DIVIDER             4       /* 50 Hz outer velocity loop (20 ms) */
#define BAL_UPRIGHT_ENTER_DEG       12.0f   /* Must hold within ±12° to enter BALANCING */
#define BAL_UPRIGHT_ENTER_TICKS     40      /* 40 * 5 ms = 200 ms */
#define BAL_FALL_CONFIRM_TICKS      6       /* 6 * 5 ms = 30 ms */
#define BAL_CAL_SAMPLES             300     /* 300 * 5 ms = 1.5 s */
#define BAL_CAL_SAMPLE_DELAY_MS     5
#define BAL_VEL_INT_LIMIT           1.5f    /* Anti-windup clamp (m) */
#define BAL_MANUAL_MAX_PCT          40.0f
#define BAL_MANUAL_MAX_MS           5000U

static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

static balance_params_t    s_params;
static balance_telemetry_t s_tel;

static bool     s_imu_ok = false;
static bool     s_req_cal = false;
static float    s_cmd_vel_ms = 0.0f;
static float    s_cmd_turn_pct = 0.0f;
static float    s_manual_m2_pct = 0.0f;
static float    s_manual_m4_pct = 0.0f;
static int64_t  s_manual_end_us = 0;

static float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static void sanitize_params(balance_params_t *p)
{
    p->angle_kp       = clampf(p->angle_kp, 0.0f, 40.0f);
    p->angle_kd       = clampf(p->angle_kd, 0.0f, 5.0f);
    p->vel_kp         = clampf(p->vel_kp, 0.0f, 30.0f);
    p->vel_ki         = clampf(p->vel_ki, 0.0f, 30.0f);
    p->turn_kd        = clampf(p->turn_kd, 0.0f, 2.0f);
    p->pitch_offset   = clampf(p->pitch_offset, -25.0f, 25.0f);
    p->max_tilt_deg   = clampf(p->max_tilt_deg, 1.0f, 20.0f);
    p->fall_angle_deg = clampf(p->fall_angle_deg, 15.0f, 60.0f);
    p->comp_alpha     = clampf(p->comp_alpha, 0.90f, 0.999f);
    p->wheel_dia_mm   = clampf(p->wheel_dia_mm, 30.0f, 150.0f);
    if (p->pwm_deadzone > 400) p->pwm_deadzone = 400;
    p->imu_axis       = (p->imu_axis == 1) ? 1 : 0;
    p->imu_sign       = (p->imu_sign >= 0) ? 1 : -1;
    p->m2_sign        = (p->m2_sign >= 0) ? 1 : -1;
    p->m4_sign        = (p->m4_sign >= 0) ? 1 : -1;
}

static void apply_hw_params(const balance_params_t *p)
{
    BalanceImu_SetFilterConfig((balance_imu_axis_t)p->imu_axis, p->imu_sign, p->comp_alpha);
    BalanceMotor_SetConfig(p->pwm_deadzone, p->m2_sign, p->m4_sign);
}

void BalanceCtrl_GetDefaultParams(balance_params_t *out)
{
    if (out == NULL) return;
    out->angle_kp       = 6.0f;
    out->angle_kd       = 0.25f;
    out->vel_kp         = 0.0f;  /* Start with pure upright PD tuning */
    out->vel_ki         = 0.0f;
    out->turn_kd        = 0.05f;
    out->pitch_offset   = 0.0f;
    out->max_tilt_deg   = 8.0f;
    out->fall_angle_deg = 35.0f;
    out->comp_alpha     = 0.988f;
    out->wheel_dia_mm   = BAL_DEFAULT_WHEEL_DIAMETER_MM; /* 68.0 mm */
    out->pwm_deadzone   = 40;
    out->imu_axis       = (uint8_t)BAL_IMU_AXIS_Y;
    out->imu_sign       = 1;
    out->m2_sign        = 1;
    out->m4_sign        = 1;
}

const char *BalanceCtrl_StateToStr(balance_state_t st)
{
    switch (st) {
    case BAL_STATE_DISARMED:     return "DISARMED";
    case BAL_STATE_CALIBRATING:  return "CALIBRATING";
    case BAL_STATE_WAIT_UPRIGHT: return "WAIT_UPRIGHT";
    case BAL_STATE_BALANCING:    return "BALANCING";
    case BAL_STATE_FALLEN:       return "FALLEN";
    case BAL_STATE_MANUAL_TEST:  return "MANUAL_TEST";
    default:                     return "UNKNOWN";
    }
}

static void Balance_Task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "Balance_Task started on Core %d (200Hz / 5ms)", xPortGetCoreID());

    /* Initial stationary gyro calibration on boot */
    if (s_imu_ok) {
        portENTER_CRITICAL(&s_mux);
        s_tel.state = BAL_STATE_CALIBRATING;
        portEXIT_CRITICAL(&s_mux);

        BalanceMotor_Coast();
        BalanceImu_CalibrateGyro(BAL_CAL_SAMPLES, BAL_CAL_SAMPLE_DELAY_MS);

        portENTER_CRITICAL(&s_mux);
        s_tel.state = BAL_STATE_DISARMED;
        portEXIT_CRITICAL(&s_mux);
    }

    int last_enc_m2 = BalanceMotor_GetEncoderM2();
    int last_enc_m4 = BalanceMotor_GetEncoderM4();
    float speed_m2_ms = 0.0f;
    float speed_m4_ms = 0.0f;
    float v_filt_ms   = 0.0f;
    float v_int       = 0.0f;
    float tilt_cmd    = 0.0f;
    int   vel_tick    = 0;
    int   upright_cnt = 0;
    int   fall_cnt    = 0;

    int64_t prev_us = esp_timer_get_time();
    TickType_t last_wake = xTaskGetTickCount();
    balance_state_t prev_state = BAL_STATE_DISARMED;

    while (1) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(BAL_LOOP_PERIOD_MS));

        int64_t t_start = esp_timer_get_time();
        float dt_s = (float)(t_start - prev_us) * 1e-6f;
        prev_us = t_start;
        if (dt_s <= 0.001f || dt_s > 0.050f) {
            dt_s = (float)BAL_LOOP_PERIOD_MS * 0.001f;
        }

        /* Snapshot parameters & command flags */
        balance_params_t p;
        balance_state_t st;
        bool do_cal;
        float cmd_vel, cmd_turn, man_m2, man_m4;
        int64_t man_end;

        portENTER_CRITICAL(&s_mux);
        p        = s_params;
        st       = s_tel.state;
        do_cal   = s_req_cal;
        s_req_cal = false;
        cmd_vel  = s_cmd_vel_ms;
        cmd_turn = s_cmd_turn_pct;
        man_m2   = s_manual_m2_pct;
        man_m4   = s_manual_m4_pct;
        man_end  = s_manual_end_us;
        portEXIT_CRITICAL(&s_mux);

        /* Handle deferred gyro calibration request safely */
        if (do_cal && s_imu_ok) {
            BalanceMotor_Coast();
            portENTER_CRITICAL(&s_mux);
            s_tel.state = BAL_STATE_CALIBRATING;
            s_tel.pwm_m2_pct = 0.0f;
            s_tel.pwm_m4_pct = 0.0f;
            portEXIT_CRITICAL(&s_mux);

            BalanceImu_CalibrateGyro(BAL_CAL_SAMPLES, BAL_CAL_SAMPLE_DELAY_MS);

            v_int = 0.0f;
            tilt_cmd = 0.0f;
            upright_cnt = 0;
            fall_cnt = 0;
            last_enc_m2 = BalanceMotor_GetEncoderM2();
            last_enc_m4 = BalanceMotor_GetEncoderM4();
            prev_us = esp_timer_get_time();
            last_wake = xTaskGetTickCount();

            portENTER_CRITICAL(&s_mux);
            s_tel.state = BAL_STATE_DISARMED;
            portEXIT_CRITICAL(&s_mux);
            continue;
        }

        /* 1. Read IMU and update complementary filter */
        balance_imu_data_t imu = {0};
        if (s_imu_ok && BalanceImu_ReadSample(&imu) == ESP_OK) {
            BalanceImu_UpdateFilter(&imu, dt_s);
        }

        /* 2. Read encoders & compute 50 Hz filtered wheel velocity */
        int cur_enc_m2 = BalanceMotor_GetEncoderM2();
        int cur_enc_m4 = BalanceMotor_GetEncoderM4();
        vel_tick++;
        if (vel_tick >= BAL_VEL_DIVIDER) {
            vel_tick = 0;
            const float vel_dt = (float)(BAL_LOOP_PERIOD_MS * BAL_VEL_DIVIDER) * 0.001f; /* 0.020 s */
            const float m_per_count = (p.wheel_dia_mm * 0.001f * (float)M_PI) / BAL_ENCODER_COUNTS_PER_REV;

            speed_m2_ms = (float)(cur_enc_m2 - last_enc_m2) * m_per_count / vel_dt;
            speed_m4_ms = (float)(cur_enc_m4 - last_enc_m4) * m_per_count / vel_dt;
            last_enc_m2 = cur_enc_m2;
            last_enc_m4 = cur_enc_m4;

            float v_avg = 0.5f * (speed_m2_ms + speed_m4_ms);
            v_filt_ms = 0.7f * v_filt_ms + 0.3f * v_avg;

            /* Outer 50 Hz velocity PI loop -> target tilt angle offset */
            if (st == BAL_STATE_BALANCING) {
                float v_err = cmd_vel - v_filt_ms;
                v_int = clampf(v_int + v_err * vel_dt, -BAL_VEL_INT_LIMIT, BAL_VEL_INT_LIMIT);
                tilt_cmd = clampf(p.vel_kp * v_err + p.vel_ki * v_int, -p.max_tilt_deg, p.max_tilt_deg);
            } else {
                v_int = 0.0f;
                tilt_cmd = 0.0f;
            }
        }

        /* 3. State machine & control output (no ESP_LOG inside high-rate path) */
        float target_pitch = p.pitch_offset;
        float pwm_m2 = 0.0f;
        float pwm_m4 = 0.0f;
        balance_state_t next_st = st;

        switch (st) {
        case BAL_STATE_WAIT_UPRIGHT:
            BalanceMotor_Coast();
            v_int = 0.0f;
            tilt_cmd = 0.0f;
            fall_cnt = 0;
            if (!s_imu_ok || !imu.valid) {
                next_st = BAL_STATE_DISARMED;
            } else if (fabsf(imu.pitch_deg - p.pitch_offset) < BAL_UPRIGHT_ENTER_DEG) {
                upright_cnt++;
                if (upright_cnt >= BAL_UPRIGHT_ENTER_TICKS) {
                    upright_cnt = 0;
                    next_st = BAL_STATE_BALANCING;
                }
            } else {
                upright_cnt = 0;
            }
            break;

        case BAL_STATE_BALANCING:
            if (!s_imu_ok || !imu.valid) {
                BalanceMotor_Coast();
                next_st = BAL_STATE_DISARMED;
                break;
            }
            if (fabsf(imu.pitch_deg - p.pitch_offset) > p.fall_angle_deg) {
                fall_cnt++;
                if (fall_cnt >= BAL_FALL_CONFIRM_TICKS) {
                    BalanceMotor_Coast();
                    v_int = 0.0f;
                    tilt_cmd = 0.0f;
                    fall_cnt = 0;
                    next_st = BAL_STATE_FALLEN;
                    break;
                }
            } else {
                fall_cnt = 0;
            }

            target_pitch = p.pitch_offset + tilt_cmd;
            {
                float angle_err = imu.pitch_deg - target_pitch;
                float u_bal = p.angle_kp * angle_err + p.angle_kd * imu.pitch_rate_dps;
                float u_yaw = cmd_turn - p.turn_kd * imu.yaw_rate_dps;
                pwm_m2 = clampf(u_bal + u_yaw, -100.0f, 100.0f);
                pwm_m4 = clampf(u_bal - u_yaw, -100.0f, 100.0f);
            }
            break;

        case BAL_STATE_MANUAL_TEST:
            if (t_start < man_end) {
                pwm_m2 = man_m2;
                pwm_m4 = man_m4;
            } else {
                BalanceMotor_Coast();
                next_st = BAL_STATE_DISARMED;
            }
            break;

        case BAL_STATE_DISARMED:
        case BAL_STATE_FALLEN:
        case BAL_STATE_CALIBRATING:
        default:
            BalanceMotor_Coast();
            upright_cnt = 0;
            fall_cnt = 0;
            v_int = 0.0f;
            tilt_cmd = 0.0f;
            break;
        }

        uint32_t loop_us = (uint32_t)(esp_timer_get_time() - t_start);

        /* Commit state & actuation only if Core 0 did not disarm us mid-tick */
        portENTER_CRITICAL(&s_mux);
        if (s_tel.state == st) {
            s_tel.state = next_st;
        } else {
            /* Async state change (e.g., ForceDisarm from OTA) takes priority */
            next_st = s_tel.state;
            pwm_m2 = 0.0f;
            pwm_m4 = 0.0f;
        }
        s_tel.imu_ok           = s_imu_ok && imu.valid;
        s_tel.pitch_deg        = imu.pitch_deg;
        s_tel.target_pitch_deg = target_pitch;
        s_tel.pitch_rate_dps   = imu.pitch_rate_dps;
        s_tel.yaw_rate_dps     = imu.yaw_rate_dps;
        s_tel.accel_g[0]       = imu.accel_g[0];
        s_tel.accel_g[1]       = imu.accel_g[1];
        s_tel.accel_g[2]       = imu.accel_g[2];
        s_tel.gyro_dps[0]      = imu.gyro_dps[0];
        s_tel.gyro_dps[1]      = imu.gyro_dps[1];
        s_tel.gyro_dps[2]      = imu.gyro_dps[2];
        s_tel.speed_m2_ms      = speed_m2_ms;
        s_tel.speed_m4_ms      = speed_m4_ms;
        s_tel.enc_m2           = cur_enc_m2;
        s_tel.enc_m4           = cur_enc_m4;
        s_tel.pwm_m2_pct       = pwm_m2;
        s_tel.pwm_m4_pct       = pwm_m4;
        s_tel.loop_us          = loop_us;
        portEXIT_CRITICAL(&s_mux);

        if (next_st == BAL_STATE_BALANCING || next_st == BAL_STATE_MANUAL_TEST) {
            BalanceMotor_SetPercent(pwm_m2, pwm_m4);
        } else {
            BalanceMotor_Coast();
        }

        if (next_st != prev_state) {
            ESP_LOGI(TAG, "State: %s -> %s (pitch=%.2f deg)",
                     BalanceCtrl_StateToStr(prev_state),
                     BalanceCtrl_StateToStr(next_st),
                     imu.pitch_deg);
            prev_state = next_st;
        }
    }
}

esp_err_t BalanceCtrl_Init(void)
{
    BalanceCtrl_GetDefaultParams(&s_params);
    if (BalanceNvs_LoadParams(&s_params) == ESP_OK) {
        sanitize_params(&s_params);
    }

    memset(&s_tel, 0, sizeof(s_tel));
    s_tel.state = BAL_STATE_DISARMED;

    esp_err_t motor_err = BalanceMotor_Init();
    if (motor_err != ESP_OK) {
        ESP_LOGE(TAG, "BalanceMotor_Init failed: %s", esp_err_to_name(motor_err));
        return motor_err;
    }

    esp_err_t imu_err = BalanceImu_Init();
    if (imu_err == ESP_OK) {
        s_imu_ok = true;
    } else {
        s_imu_ok = false;
        ESP_LOGE(TAG, "BalanceImu_Init failed (%s). Running in safe DISARMED mode.", esp_err_to_name(imu_err));
    }

    apply_hw_params(&s_params);

    BaseType_t ret = xTaskCreatePinnedToCore(Balance_Task, "Balance_Task", 8192, NULL, 15, NULL, 1);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create Balance_Task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void BalanceCtrl_Arm(void)
{
    if (!s_imu_ok) {
        ESP_LOGW(TAG, "Cannot ARM: IMU not ready");
        return;
    }
    portENTER_CRITICAL(&s_mux);
    if (s_tel.state == BAL_STATE_DISARMED || s_tel.state == BAL_STATE_FALLEN) {
        s_tel.state    = BAL_STATE_WAIT_UPRIGHT;
        s_cmd_vel_ms   = 0.0f;
        s_cmd_turn_pct = 0.0f;
    }
    portEXIT_CRITICAL(&s_mux);
}

void BalanceCtrl_Disarm(void)
{
    portENTER_CRITICAL(&s_mux);
    if (s_tel.state != BAL_STATE_CALIBRATING) {
        s_tel.state      = BAL_STATE_DISARMED;
        s_cmd_vel_ms     = 0.0f;
        s_cmd_turn_pct   = 0.0f;
        s_manual_m2_pct  = 0.0f;
        s_manual_m4_pct  = 0.0f;
        s_manual_end_us  = 0;
        s_tel.pwm_m2_pct = 0.0f;
        s_tel.pwm_m4_pct = 0.0f;
    }
    portEXIT_CRITICAL(&s_mux);
    BalanceMotor_Coast();
}

void BalanceCtrl_ForceDisarm(void)
{
    portENTER_CRITICAL(&s_mux);
    s_req_cal        = false;
    s_tel.state      = BAL_STATE_DISARMED;
    s_cmd_vel_ms     = 0.0f;
    s_cmd_turn_pct   = 0.0f;
    s_manual_m2_pct  = 0.0f;
    s_manual_m4_pct  = 0.0f;
    s_manual_end_us  = 0;
    s_tel.pwm_m2_pct = 0.0f;
    s_tel.pwm_m4_pct = 0.0f;
    portEXIT_CRITICAL(&s_mux);
    BalanceMotor_Coast();
    ESP_LOGW(TAG, "ForceDisarm executed — motors coasted");
}

void BalanceCtrl_RequestCalibrate(void)
{
    if (!s_imu_ok) {
        ESP_LOGW(TAG, "Cannot calibrate: IMU not ready");
        return;
    }
    BalanceCtrl_Disarm();
    portENTER_CRITICAL(&s_mux);
    s_req_cal = true;
    portEXIT_CRITICAL(&s_mux);
}

void BalanceCtrl_SetZeroPitch(void)
{
    portENTER_CRITICAL(&s_mux);
    float cur_pitch = s_tel.pitch_deg;
    s_params.pitch_offset = clampf(cur_pitch, -25.0f, 25.0f);
    portEXIT_CRITICAL(&s_mux);
    ESP_LOGI(TAG, "pitch_offset set to %.2f deg", cur_pitch);
}

void BalanceCtrl_SetDriveCmd(float vel_ms, float turn_pct)
{
    portENTER_CRITICAL(&s_mux);
    s_cmd_vel_ms   = clampf(vel_ms, -0.8f, 0.8f);
    s_cmd_turn_pct = clampf(turn_pct, -40.0f, 40.0f);
    portEXIT_CRITICAL(&s_mux);
}

esp_err_t BalanceCtrl_ManualTest(float m2_pct, float m4_pct, uint32_t duration_ms)
{
    if (duration_ms == 0) {
        BalanceCtrl_Disarm();
        return ESP_OK;
    }
    if (duration_ms > BAL_MANUAL_MAX_MS) {
        duration_ms = BAL_MANUAL_MAX_MS;
    }

    float c2 = clampf(m2_pct, -BAL_MANUAL_MAX_PCT, BAL_MANUAL_MAX_PCT);
    float c4 = clampf(m4_pct, -BAL_MANUAL_MAX_PCT, BAL_MANUAL_MAX_PCT);
    int64_t end_us = esp_timer_get_time() + (int64_t)duration_ms * 1000LL;

    bool allowed = false;
    portENTER_CRITICAL(&s_mux);
    if (s_tel.state == BAL_STATE_DISARMED || s_tel.state == BAL_STATE_MANUAL_TEST || s_tel.state == BAL_STATE_FALLEN) {
        s_manual_m2_pct = c2;
        s_manual_m4_pct = c4;
        s_manual_end_us = end_us;
        s_tel.state     = BAL_STATE_MANUAL_TEST;
        allowed = true;
    }
    portEXIT_CRITICAL(&s_mux);

    if (!allowed) {
        return ESP_ERR_INVALID_STATE;
    }
    ESP_LOGI(TAG, "Manual test: M2=%.1f%% M4=%.1f%% for %lu ms", c2, c4, (unsigned long)duration_ms);
    return ESP_OK;
}

void BalanceCtrl_GetParams(balance_params_t *out)
{
    if (out == NULL) return;
    portENTER_CRITICAL(&s_mux);
    *out = s_params;
    portEXIT_CRITICAL(&s_mux);
}

void BalanceCtrl_SetParams(const balance_params_t *in)
{
    if (in == NULL) return;
    balance_params_t p = *in;
    sanitize_params(&p);

    portENTER_CRITICAL(&s_mux);
    s_params = p;
    portEXIT_CRITICAL(&s_mux);

    apply_hw_params(&p);
}

esp_err_t BalanceCtrl_SaveParamsNVS(void)
{
    balance_params_t p;
    BalanceCtrl_GetParams(&p);
    return BalanceNvs_SaveParams(&p);
}

esp_err_t BalanceCtrl_ResetParamsNVS(void)
{
    balance_params_t p;
    BalanceCtrl_GetDefaultParams(&p);
    BalanceCtrl_SetParams(&p);
    return BalanceNvs_EraseParams();
}

void BalanceCtrl_GetTelemetry(balance_telemetry_t *out)
{
    if (out == NULL) return;
    portENTER_CRITICAL(&s_mux);
    *out = s_tel;
    portEXIT_CRITICAL(&s_mux);
}
