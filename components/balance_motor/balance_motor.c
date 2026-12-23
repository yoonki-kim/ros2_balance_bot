#include "balance_motor.h"

#include <math.h>

#include "driver/ledc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"

#include "encoder.h"

static const char *TAG = "BAL_MOTOR";

#define BAL_LEDC_MODE           LEDC_LOW_SPEED_MODE
#define BAL_LEDC_TIMER          LEDC_TIMER_0
#define BAL_LEDC_RES            LEDC_TIMER_10_BIT

#define BAL_LEDC_CH_M2_FWD      LEDC_CHANNEL_0
#define BAL_LEDC_CH_M2_REV      LEDC_CHANNEL_1
#define BAL_LEDC_CH_M4_FWD      LEDC_CHANNEL_2
#define BAL_LEDC_CH_M4_REV      LEDC_CHANNEL_3

static portMUX_TYPE s_cfg_mux = portMUX_INITIALIZER_UNLOCKED;
static uint16_t s_deadzone = 40;
static int8_t   s_m2_sign  = 1;
static int8_t   s_m4_sign  = 1;
static bool     s_inited   = false;

static void set_ch_duty(ledc_channel_t ch, uint32_t duty)
{
    ledc_set_duty(BAL_LEDC_MODE, ch, duty);
    ledc_update_duty(BAL_LEDC_MODE, ch);
}

static uint32_t pct_to_duty(float abs_pct, uint16_t deadzone)
{
    if (abs_pct > 100.0f) {
        abs_pct = 100.0f;
    }
    if (deadzone > 400) {
        deadzone = 400;
    }
    float span = (float)(BAL_MOTOR_PWM_MAX_DUTY - deadzone);
    float duty_f = (float)deadzone + (abs_pct / 100.0f) * span;
    if (duty_f > (float)BAL_MOTOR_PWM_MAX_DUTY) {
        return BAL_MOTOR_PWM_MAX_DUTY;
    }
    return (uint32_t)(duty_f + 0.5f);
}

static void drive_channel(ledc_channel_t ch_fwd, ledc_channel_t ch_rev, float pct, uint16_t deadzone)
{
    if (fabsf(pct) < 0.5f) {
        set_ch_duty(ch_fwd, 0);
        set_ch_duty(ch_rev, 0);
        return;
    }

    uint32_t duty = pct_to_duty(fabsf(pct), deadzone);
    if (pct > 0.0f) {
        set_ch_duty(ch_rev, 0);
        set_ch_duty(ch_fwd, duty);
    } else {
        set_ch_duty(ch_fwd, 0);
        set_ch_duty(ch_rev, duty);
    }
}

esp_err_t BalanceMotor_Init(void)
{
    /* Reuse untouched encoder component (initializes M2 & M4 PCNT only) */
    Encoder_Init();

    ledc_timer_config_t timer_cfg = {
        .speed_mode       = BAL_LEDC_MODE,
        .duty_resolution  = BAL_LEDC_RES,
        .timer_num        = BAL_LEDC_TIMER,
        .freq_hz          = BAL_MOTOR_PWM_FREQ_HZ,
        .clk_cfg          = LEDC_AUTO_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ledc_timer_config failed: %s", esp_err_to_name(err));
        return err;
    }

    const struct {
        ledc_channel_t ch;
        int gpio;
    } channels[4] = {
        { BAL_LEDC_CH_M2_FWD, BAL_MOTOR_M2_PWMA_GPIO },
        { BAL_LEDC_CH_M2_REV, BAL_MOTOR_M2_PWMB_GPIO },
        { BAL_LEDC_CH_M4_FWD, BAL_MOTOR_M4_PWMA_GPIO },
        { BAL_LEDC_CH_M4_REV, BAL_MOTOR_M4_PWMB_GPIO },
    };

    for (int i = 0; i < 4; i++) {
        ledc_channel_config_t ch_cfg = {
            .speed_mode = BAL_LEDC_MODE,
            .channel    = channels[i].ch,
            .timer_sel  = BAL_LEDC_TIMER,
            .intr_type  = LEDC_INTR_DISABLE,
            .gpio_num   = channels[i].gpio,
            .duty       = 0,
            .hpoint     = 0,
        };
        err = ledc_channel_config(&ch_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "ledc_channel_config ch=%d gpio=%d failed: %s",
                     channels[i].ch, channels[i].gpio, esp_err_to_name(err));
            return err;
        }
    }

    s_inited = true;
    BalanceMotor_Coast();
    ESP_LOGI(TAG, "Initialized M2(GPIO%d/%d) & M4(GPIO%d/%d) LEDC @ %dHz (10-bit). M1/M3 disabled.",
             BAL_MOTOR_M2_PWMA_GPIO, BAL_MOTOR_M2_PWMB_GPIO,
             BAL_MOTOR_M4_PWMA_GPIO, BAL_MOTOR_M4_PWMB_GPIO,
             BAL_MOTOR_PWM_FREQ_HZ);
    return ESP_OK;
}

void BalanceMotor_SetConfig(uint16_t deadzone_ticks, int8_t m2_sign, int8_t m4_sign)
{
    if (deadzone_ticks > 400) {
        deadzone_ticks = 400;
    }
    int8_t s2 = (m2_sign >= 0) ? 1 : -1;
    int8_t s4 = (m4_sign >= 0) ? 1 : -1;

    portENTER_CRITICAL(&s_cfg_mux);
    s_deadzone = deadzone_ticks;
    s_m2_sign  = s2;
    s_m4_sign  = s4;
    portEXIT_CRITICAL(&s_cfg_mux);
}

void BalanceMotor_SetPercent(float m2_pct, float m4_pct)
{
    if (!s_inited) {
        return;
    }
    uint16_t dz;
    int8_t s2, s4;
    portENTER_CRITICAL(&s_cfg_mux);
    dz = s_deadzone;
    s2 = s_m2_sign;
    s4 = s_m4_sign;
    portEXIT_CRITICAL(&s_cfg_mux);

    drive_channel(BAL_LEDC_CH_M2_FWD, BAL_LEDC_CH_M2_REV, m2_pct * (float)s2, dz);
    drive_channel(BAL_LEDC_CH_M4_FWD, BAL_LEDC_CH_M4_REV, m4_pct * (float)s4, dz);
}

void BalanceMotor_Coast(void)
{
    if (!s_inited) {
        return;
    }
    set_ch_duty(BAL_LEDC_CH_M2_FWD, 0);
    set_ch_duty(BAL_LEDC_CH_M2_REV, 0);
    set_ch_duty(BAL_LEDC_CH_M4_FWD, 0);
    set_ch_duty(BAL_LEDC_CH_M4_REV, 0);
}

void BalanceMotor_Brake(void)
{
    if (!s_inited) {
        return;
    }
    set_ch_duty(BAL_LEDC_CH_M2_FWD, BAL_MOTOR_PWM_MAX_DUTY);
    set_ch_duty(BAL_LEDC_CH_M2_REV, BAL_MOTOR_PWM_MAX_DUTY);
    set_ch_duty(BAL_LEDC_CH_M4_FWD, BAL_MOTOR_PWM_MAX_DUTY);
    set_ch_duty(BAL_LEDC_CH_M4_REV, BAL_MOTOR_PWM_MAX_DUTY);
}

int BalanceMotor_GetEncoderM2(void)
{
    int8_t s2;
    portENTER_CRITICAL(&s_cfg_mux);
    s2 = s_m2_sign;
    portEXIT_CRITICAL(&s_cfg_mux);
    return Encoder_Get_Count_M2() * (int)s2;
}

int BalanceMotor_GetEncoderM4(void)
{
    int8_t s4;
    portENTER_CRITICAL(&s_cfg_mux);
    s4 = s_m4_sign;
    portEXIT_CRITICAL(&s_cfg_mux);
    return Encoder_Get_Count_M4() * (int)s4;
}
