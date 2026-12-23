#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "balance_ctrl.h"
#include "balance_imu.h"
#include "balance_web.h"
#include "flash.h"
#include "key.h"

static const char *TAG = "MAIN";

// ============================================================================
// Version History
// ============================================================================
// v0.1.4: Web serial console fix (cli_printf dual UART+WS output, 2KB boot log ring buffer)
// v0.1.3: Verified wireless OTA image (ota_1 boot & live WS telemetry check)
// v0.1.2: HTTPD 2048B header limit (fix 431), WS send mutex, sequential OTA writes
// v0.1.1: Wi-Fi WIFI_PS_NONE, Captive Portal STA-IP redirect fix, UART printable filter
// v0.1.0: Self-balancing robot integrated firmware (Phase 1~3)
//         - Confirmed M2 & M4 dual-wheel drive, 68mm wheel diameter
//         - Isolated new modules: balance_imu, balance_motor, balance_ctrl, balance_web
//         - 200Hz Core 1 complementary filter + cascade PID balancing controller
//         - Real-time 10Hz JSON Web Dashboard, NVS tuning persistence, Safe OTA interlock
// v0.0.1: Web dashboard enhancements (Live monitoring, OTA, Terminal logs)
// ============================================================================
#define APP_VERSION "v0.1.4"

#define STATUS_LED_GPIO     45

static bool g_imu_mon_active = false;
static char g_input_buf[128] = {0};
static int  g_input_idx = 0;

static void cli_printf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    if (n >= (int)sizeof(buf)) {
        n = (int)sizeof(buf) - 1;
    }
    buf[n] = '\0';
    fputs(buf, stdout);
    fflush(stdout);
    BalanceWeb_LogText(buf, (size_t)n);
}

static void init_status_led(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << STATUS_LED_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(STATUS_LED_GPIO, 0);
}

static void build_cfg_json(char *buf, size_t buf_len)
{
    balance_params_t p;
    BalanceCtrl_GetParams(&p);
    snprintf(buf, buf_len,
             "{\"t\":\"cfg\",\"ver\":\"%s\","
             "\"akp\":%.3f,\"akd\":%.3f,\"vkp\":%.3f,\"vki\":%.3f,\"tkd\":%.3f,"
             "\"poff\":%.2f,\"mtilt\":%.1f,\"fall\":%.1f,\"alpha\":%.3f,\"wdia\":%.1f,"
             "\"dz\":%u,\"axis\":%u,\"isign\":%d,\"m2s\":%d,\"m4s\":%d}",
             APP_VERSION,
             p.angle_kp, p.angle_kd, p.vel_kp, p.vel_ki, p.turn_kd,
             p.pitch_offset, p.max_tilt_deg, p.fall_angle_deg, p.comp_alpha, p.wheel_dia_mm,
             (unsigned)p.pwm_deadzone, (unsigned)p.imu_axis,
             (int)p.imu_sign, (int)p.m2_sign, (int)p.m4_sign);
}

static void broadcast_cfg_json(void)
{
    char buf[320];
    build_cfg_json(buf, sizeof(buf));
    BalanceWeb_BroadcastText(buf, strlen(buf));
}

static void on_ws_connect(int fd)
{
    char buf[320];
    build_cfg_json(buf, sizeof(buf));
    BalanceWeb_SendTextToClient(fd, buf, strlen(buf));
}

static void print_status(void)
{
    balance_telemetry_t t;
    balance_params_t p;
    float bias[3] = {0};
    char ip[20] = {0};
    BalanceCtrl_GetTelemetry(&t);
    BalanceCtrl_GetParams(&p);
    BalanceImu_GetGyroBias(bias);
    BalanceWeb_GetIpString(ip, sizeof(ip));

    cli_printf("\n--- Balance Bot Status (%s) ---\n", APP_VERSION);
    cli_printf("  State        : %s | IMU: %s | IP: %s\n",
               BalanceCtrl_StateToStr(t.state), t.imu_ok ? "OK" : "ERR", ip);
    cli_printf("  Pitch        : %.2f deg (offset=%.2f, target=%.2f, rate=%.1f dps)\n",
               t.pitch_deg, p.pitch_offset, t.target_pitch_deg, t.pitch_rate_dps);
    cli_printf("  Accel (g)    : [%.3f, %.3f, %.3f]\n", t.accel_g[0], t.accel_g[1], t.accel_g[2]);
    cli_printf("  Gyro Bias    : [%.3f, %.3f, %.3f] dps\n", bias[0], bias[1], bias[2]);
    cli_printf("  M2 / M4      : Speed=(%.3f / %.3f) m/s | Enc=(%d / %d) | PWM=(%.1f%% / %.1f%%)\n",
               t.speed_m2_ms, t.speed_m4_ms, t.enc_m2, t.enc_m4, t.pwm_m2_pct, t.pwm_m4_pct);
    cli_printf("  Gains        : akp=%.2f akd=%.3f vkp=%.2f vki=%.2f tkd=%.3f dz=%u wdia=%.1fmm\n",
               p.angle_kp, p.angle_kd, p.vel_kp, p.vel_ki, p.turn_kd, (unsigned)p.pwm_deadzone, p.wheel_dia_mm);
    cli_printf("  Axis/Signs   : axis=%u imu=%d m2=%d m4=%d | loop=%lu us\n",
               (unsigned)p.imu_axis, (int)p.imu_sign, (int)p.m2_sign, (int)p.m4_sign, (unsigned long)t.loop_us);
}

static bool set_param_by_name(const char *key, float val)
{
    balance_params_t p;
    BalanceCtrl_GetParams(&p);

    if (strcmp(key, "akp") == 0)         p.angle_kp = val;
    else if (strcmp(key, "akd") == 0)    p.angle_kd = val;
    else if (strcmp(key, "vkp") == 0)    p.vel_kp = val;
    else if (strcmp(key, "vki") == 0)    p.vel_ki = val;
    else if (strcmp(key, "tkd") == 0)    p.turn_kd = val;
    else if (strcmp(key, "poff") == 0)   p.pitch_offset = val;
    else if (strcmp(key, "mtilt") == 0)  p.max_tilt_deg = val;
    else if (strcmp(key, "fall") == 0)   p.fall_angle_deg = val;
    else if (strcmp(key, "alpha") == 0)  p.comp_alpha = val;
    else if (strcmp(key, "wdia") == 0)   p.wheel_dia_mm = val;
    else if (strcmp(key, "dz") == 0)     p.pwm_deadzone = (val < 0.0f) ? 0 : (uint16_t)val;
    else if (strcmp(key, "axis") == 0)   p.imu_axis = (val > 0.5f) ? 1 : 0;
    else if (strcmp(key, "isign") == 0)  p.imu_sign = (val >= 0.0f) ? 1 : -1;
    else if (strcmp(key, "m2s") == 0)    p.m2_sign = (val >= 0.0f) ? 1 : -1;
    else if (strcmp(key, "m4s") == 0)    p.m4_sign = (val >= 0.0f) ? 1 : -1;
    else return false;

    BalanceCtrl_SetParams(&p);
    return true;
}

static void process_cli_command(const char *line)
{
    char cmd[16] = {0};
    char arg1s[24] = {0};
    float arg1 = 0.0f, arg2 = 0.0f, arg3 = 0.0f;

    int parsed = sscanf(line, "%15s", cmd);
    if (parsed <= 0) return;

    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "h") == 0) {
        cli_printf("\n--- Balance Bot CLI (%s) ---\n", APP_VERSION);
        cli_printf("  arm                  - Arm self-balancing controller\n");
        cli_printf("  disarm | s           - Emergency stop / disarm motors\n");
        cli_printf("  cal                  - Stationary gyro bias calibration\n");
        cli_printf("  zero                 - Capture current pitch as pitch_offset\n");
        cli_printf("  status | p           - Print full status & sensor readings\n");
        cli_printf("  imu                  - Toggle 5Hz serial IMU monitor\n");
        cli_printf("  test <m2> <m4> [ms]  - Low-power M2/M4 polarity test (max ±40%%)\n");
        cli_printf("  set <key> <val>      - Set param (akp/akd/vkp/vki/tkd/poff/dz/fall/alpha/wdia/axis/isign/m2s/m4s)\n");
        cli_printf("  save                 - Save params to NVS\n");
        cli_printf("  reset                - Reset params to defaults & clear NVS\n");
        cli_printf("  reboot               - Restart ESP32-S3\n");
    } else if (strcmp(cmd, "arm") == 0) {
        BalanceCtrl_Arm();
        cli_printf("Command: ARM requested\n");
    } else if (strcmp(cmd, "disarm") == 0 || strcmp(cmd, "s") == 0) {
        BalanceCtrl_Disarm();
        cli_printf("Command: DISARM / Motors coasted\n");
    } else if (strcmp(cmd, "cal") == 0) {
        BalanceCtrl_RequestCalibrate();
        cli_printf("Command: Gyro calibration requested (keep robot still ~1.5s)\n");
    } else if (strcmp(cmd, "zero") == 0) {
        BalanceCtrl_SetZeroPitch();
        broadcast_cfg_json();
        cli_printf("Command: Zero pitch offset captured\n");
    } else if (strcmp(cmd, "status") == 0 || strcmp(cmd, "p") == 0) {
        print_status();
    } else if (strcmp(cmd, "imu") == 0) {
        g_imu_mon_active = !g_imu_mon_active;
        cli_printf("Serial IMU monitor: %s\n", g_imu_mon_active ? "ON" : "OFF");
    } else if (strcmp(cmd, "test") == 0) {
        int n = sscanf(line, "%15s %f %f %f", cmd, &arg1, &arg2, &arg3);
        if (n < 3) {
            cli_printf("Usage: test <m2_pct> <m4_pct> [duration_ms]\n");
        } else {
            uint32_t ms = (n >= 4) ? (uint32_t)arg3 : 1500U;
            esp_err_t err = BalanceCtrl_ManualTest(arg1, arg2, ms);
            cli_printf("Manual test result: %s\n", esp_err_to_name(err));
        }
    } else if (strcmp(cmd, "set") == 0) {
        if (sscanf(line, "%15s %23s %f", cmd, arg1s, &arg2) < 3) {
            cli_printf("Usage: set <key> <val>\n");
        } else if (set_param_by_name(arg1s, arg2)) {
            broadcast_cfg_json();
            cli_printf("Param updated: %s = %.3f (use 'save' to persist)\n", arg1s, arg2);
        } else {
            cli_printf("Unknown param key: %s\n", arg1s);
        }
    } else if (strcmp(cmd, "save") == 0) {
        esp_err_t err = BalanceCtrl_SaveParamsNVS();
        cli_printf("NVS save: %s\n", esp_err_to_name(err));
    } else if (strcmp(cmd, "reset") == 0) {
        esp_err_t err = BalanceCtrl_ResetParamsNVS();
        broadcast_cfg_json();
        cli_printf("Params reset to default (%s)\n", esp_err_to_name(err));
    } else if (strcmp(cmd, "reboot") == 0) {
        BalanceCtrl_ForceDisarm();
        cli_printf("Rebooting...\n");
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
    } else {
        cli_printf("Unknown command: %s (type 'help')\n", cmd);
    }
}

static void on_ws_message(const char *msg, size_t len)
{
    (void)len;
    if (msg[0] != '{') {
        process_cli_command(msg);
        return;
    }

    cJSON *root = cJSON_Parse(msg);
    if (!root) {
        return;
    }

    const cJSON *jcmd = cJSON_GetObjectItem(root, "cmd");
    if (!cJSON_IsString(jcmd) || !jcmd->valuestring) {
        cJSON_Delete(root);
        return;
    }
    const char *cmd = jcmd->valuestring;

    if (strcmp(cmd, "arm") == 0) {
        BalanceCtrl_Arm();
    } else if (strcmp(cmd, "disarm") == 0) {
        BalanceCtrl_Disarm();
    } else if (strcmp(cmd, "cal") == 0) {
        BalanceCtrl_RequestCalibrate();
    } else if (strcmp(cmd, "zero") == 0) {
        BalanceCtrl_SetZeroPitch();
        broadcast_cfg_json();
    } else if (strcmp(cmd, "get_cfg") == 0) {
        broadcast_cfg_json();
    } else if (strcmp(cmd, "set_cfg") == 0) {
        balance_params_t p;
        BalanceCtrl_GetParams(&p);
        const cJSON *it;
        if ((it = cJSON_GetObjectItem(root, "akp")) && cJSON_IsNumber(it))   p.angle_kp = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "akd")) && cJSON_IsNumber(it))   p.angle_kd = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "vkp")) && cJSON_IsNumber(it))   p.vel_kp = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "vki")) && cJSON_IsNumber(it))   p.vel_ki = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "tkd")) && cJSON_IsNumber(it))   p.turn_kd = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "poff")) && cJSON_IsNumber(it))  p.pitch_offset = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "mtilt")) && cJSON_IsNumber(it)) p.max_tilt_deg = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "fall")) && cJSON_IsNumber(it))  p.fall_angle_deg = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "alpha")) && cJSON_IsNumber(it)) p.comp_alpha = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "wdia")) && cJSON_IsNumber(it))  p.wheel_dia_mm = (float)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "dz")) && cJSON_IsNumber(it))    p.pwm_deadzone = (it->valuedouble < 0) ? 0 : (uint16_t)it->valuedouble;
        if ((it = cJSON_GetObjectItem(root, "axis")) && cJSON_IsNumber(it))  p.imu_axis = (it->valuedouble > 0.5) ? 1 : 0;
        if ((it = cJSON_GetObjectItem(root, "isign")) && cJSON_IsNumber(it)) p.imu_sign = (it->valuedouble >= 0) ? 1 : -1;
        if ((it = cJSON_GetObjectItem(root, "m2s")) && cJSON_IsNumber(it))   p.m2_sign = (it->valuedouble >= 0) ? 1 : -1;
        if ((it = cJSON_GetObjectItem(root, "m4s")) && cJSON_IsNumber(it))   p.m4_sign = (it->valuedouble >= 0) ? 1 : -1;
        BalanceCtrl_SetParams(&p);
        broadcast_cfg_json();
        ESP_LOGI(TAG, "Applied RAM params (akp=%.2f akd=%.3f poff=%.2f dz=%u)",
                 p.angle_kp, p.angle_kd, p.pitch_offset, (unsigned)p.pwm_deadzone);
    } else if (strcmp(cmd, "save_nvs") == 0) {
        esp_err_t err = BalanceCtrl_SaveParamsNVS();
        ESP_LOGI(TAG, "NVS save: %s", esp_err_to_name(err));
    } else if (strcmp(cmd, "reset_nvs") == 0) {
        BalanceCtrl_ResetParamsNVS();
        broadcast_cfg_json();
        ESP_LOGI(TAG, "Params reset to defaults");
    } else if (strcmp(cmd, "test") == 0) {
        const cJSON *jm2 = cJSON_GetObjectItem(root, "m2");
        const cJSON *jm4 = cJSON_GetObjectItem(root, "m4");
        const cJSON *jms = cJSON_GetObjectItem(root, "ms");
        float m2 = cJSON_IsNumber(jm2) ? (float)jm2->valuedouble : 0.0f;
        float m4 = cJSON_IsNumber(jm4) ? (float)jm4->valuedouble : 0.0f;
        uint32_t ms = cJSON_IsNumber(jms) ? (uint32_t)jms->valuedouble : 1500U;
        if (BalanceCtrl_ManualTest(m2, m4, ms) != ESP_OK) {
            ESP_LOGW(TAG, "Manual test rejected (must be DISARMED)");
        }
    } else if (strcmp(cmd, "drive") == 0) {
        const cJSON *jv = cJSON_GetObjectItem(root, "v");
        const cJSON *jw = cJSON_GetObjectItem(root, "w");
        BalanceCtrl_SetDriveCmd(cJSON_IsNumber(jv) ? (float)jv->valuedouble : 0.0f,
                                cJSON_IsNumber(jw) ? (float)jw->valuedouble : 0.0f);
    } else if (strcmp(cmd, "cli") == 0) {
        const cJSON *jl = cJSON_GetObjectItem(root, "line");
        if (cJSON_IsString(jl) && jl->valuestring) {
            process_cli_command(jl->valuestring);
        }
    }

    cJSON_Delete(root);
}

static void Telemetry_Task(void *arg)
{
    (void)arg;
    uint32_t tick = 0;
    int key1_hold_ticks = 0;
    bool key1_long_fired = false;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(100)); /* 10 Hz */
        tick++;

        balance_telemetry_t t;
        BalanceCtrl_GetTelemetry(&t);

        /* KEY1 (GPIO42, active low): short press = ARM/DISARM, long press 1.5s = calibrate */
        if (gpio_get_level(KEY_GPIO_USER1) == 0) {
            key1_hold_ticks++;
            if (key1_hold_ticks >= 15 && !key1_long_fired) {
                key1_long_fired = true;
                BalanceCtrl_RequestCalibrate();
            }
        } else {
            if (key1_hold_ticks >= 1 && key1_hold_ticks < 15 && !key1_long_fired) {
                if (t.state == BAL_STATE_BALANCING || t.state == BAL_STATE_WAIT_UPRIGHT) {
                    BalanceCtrl_Disarm();
                } else if (t.state == BAL_STATE_DISARMED || t.state == BAL_STATE_FALLEN) {
                    BalanceCtrl_Arm();
                }
            }
            key1_hold_ticks = 0;
            key1_long_fired = false;
        }

        /* Status LED (GPIO45) pattern */
        int led_on = 0;
        switch (t.state) {
        case BAL_STATE_BALANCING:    led_on = 1; break;
        case BAL_STATE_WAIT_UPRIGHT: led_on = (tick % 2 == 0); break;
        case BAL_STATE_CALIBRATING:  led_on = (tick % 2 == 0); break;
        case BAL_STATE_FALLEN:       led_on = ((tick % 10) < 1); break;
        default:                     led_on = ((tick % 10) < 2); break;
        }
        gpio_set_level(STATUS_LED_GPIO, led_on);

        /* 10 Hz JSON telemetry to WebSocket dashboard */
        if (BalanceWeb_HasClients()) {
            char jbuf[256];
            int n = snprintf(jbuf, sizeof(jbuf),
                             "{\"t\":\"tel\",\"st\":\"%s\",\"imu\":%d,"
                             "\"p\":%.2f,\"tp\":%.2f,\"pr\":%.1f,"
                             "\"w2\":%.1f,\"w4\":%.1f,"
                             "\"s2\":%.3f,\"s4\":%.3f,"
                             "\"e2\":%d,\"e4\":%d,\"lu\":%lu}",
                             BalanceCtrl_StateToStr(t.state), t.imu_ok ? 1 : 0,
                             t.pitch_deg, t.target_pitch_deg, t.pitch_rate_dps,
                             t.pwm_m2_pct, t.pwm_m4_pct,
                             t.speed_m2_ms, t.speed_m4_ms,
                             t.enc_m2, t.enc_m4, (unsigned long)t.loop_us);
            if (n > 0) {
                BalanceWeb_BroadcastText(jbuf, (size_t)n);
            }
        }

        /* Optional 5 Hz IMU printout (UART + Web Serial Console) */
        if (g_imu_mon_active && (tick % 2 == 0)) {
            char line[160];
            int n = snprintf(line, sizeof(line),
                             "[IMU] %s | P=%.2f° dP=%.1f dps | M2=%.2fm/s(%d) M4=%.2fm/s(%d) | PWM=%.0f/%.0f%% | %luus\n",
                             BalanceCtrl_StateToStr(t.state), t.pitch_deg, t.pitch_rate_dps,
                             t.speed_m2_ms, t.enc_m2, t.speed_m4_ms, t.enc_m4,
                             t.pwm_m2_pct, t.pwm_m4_pct, (unsigned long)t.loop_us);
            if (n > 0) {
                if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;
                printf("\r\33[2K%sbot> %s", line, g_input_buf);
                fflush(stdout);
                BalanceWeb_BroadcastText(line, (size_t)n);
            }
        }
    }
}

static void Console_Task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));

    printf("\n==============================================\n");
    printf("  ESP32-S3 Balance Bot (%s) — M2 & M4 / 68mm\n", APP_VERSION);
    printf("  Type 'help' for CLI commands.\n");
    printf("==============================================\n\nbot> ");
    fflush(stdout);

    while (1) {
        int c = getchar();
        if (c == EOF || c < 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (c == '\n' || c == '\r') {
            if (g_input_idx == 0) {
                printf("\nbot> ");
                fflush(stdout);
                continue;
            }
            putchar('\n');
            fflush(stdout);

            char line[128];
            strncpy(line, g_input_buf, sizeof(line) - 1);
            line[sizeof(line) - 1] = '\0';
            memset(g_input_buf, 0, sizeof(g_input_buf));
            g_input_idx = 0;

            process_cli_command(line);
            printf("\nbot> ");
            fflush(stdout);
        } else if (c == '\b' || c == 127) {
            if (g_input_idx > 0) {
                g_input_idx--;
                g_input_buf[g_input_idx] = '\0';
                printf("\b \b");
                fflush(stdout);
            }
        } else if (c >= 32 && c <= 126 && g_input_idx < (int)sizeof(g_input_buf) - 1) {
            g_input_buf[g_input_idx++] = (char)c;
            g_input_buf[g_input_idx] = '\0';
            putchar(c);
            fflush(stdout);
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Starting ESP32-S3 Balance Bot %s (M2 & M4, 68mm wheels)", APP_VERSION);

    Flash_Init();
    BalanceWeb_InitLogCapture();
    Key_Init();
    init_status_led();

    /* Confirm running OTA image is valid (prevents rollback if enabled) */
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t ota_state;
    if (running && esp_ota_get_state_partition(running, &ota_state) == ESP_OK) {
        if (ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
            esp_ota_mark_app_valid_cancel_rollback();
            ESP_LOGI(TAG, "OTA partition %s marked valid", running->label);
        }
    }

    /* Core 1: 200Hz Real-time Balancing Controller */
    BalanceCtrl_Init();

    /* Core 0: Wi-Fi / Captive Portal / WebSocket Dashboard / Safe OTA */
    BalanceWeb_SetPreOtaCallback(BalanceCtrl_ForceDisarm);
    BalanceWeb_SetWsConnectCallback(on_ws_connect);
    BalanceWeb_SetWsMsgCallback(on_ws_message);
    BalanceWeb_Init(APP_VERSION);

    /* Core 0: Telemetry, KEY1/LED, and UART CLI */
    xTaskCreatePinnedToCore(Telemetry_Task, "Telemetry_Task", 4096, NULL, 5, NULL, 0);
    xTaskCreatePinnedToCore(Console_Task, "Console_Task", 4096, NULL, 4, NULL, 0);

    ESP_LOGI(TAG, "System initialization complete.");
}
