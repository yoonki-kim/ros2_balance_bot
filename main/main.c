#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "motor.h"
#include "encoder.h"
#include "pwm_motor.h"
#include "flash.h"
#include "web_server.h"

static const char *TAG = "MAIN";

// ============================================================================
// Version History
// ============================================================================
// v0.0.1: Web dashboard enhancements (Live monitoring, OTA, Terminal logs)
//         - Separated global monitoring logic from serial console output
//         - Filtered periodic logs in web terminal
//         - ANSI color parsing for web terminal
// ============================================================================
#define APP_VERSION "v0.0.1"

// Global variable to control monitoring status
static bool g_monitor_active = false;

// Global input buffer to preserve current typing when monitoring output happens
static char g_input_buf[128] = {0};
static int g_input_idx = 0;

// Centralized CLI Command Processing
static void process_cli_command(const char *line)
{
    char cmd[16];
    float arg1 = 0.0f, arg2 = 0.0f, arg3 = 0.0f;
    int parsed = sscanf(line, "%s %f %f %f", cmd, &arg1, &arg2, &arg3);

    if (parsed <= 0) return;

    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "h") == 0)
    {
        printf("\n--- Commands ---\n");
        printf("  f <speed>      - Move forward (m/s)\n");
        printf("  b <speed>      - Move backward (m/s)\n");
        printf("  s              - Stop motors (brake)\n");
        printf("  pid <p> <i> <d>- Update PID constants\n");
        printf("  p              - Print current status\n");
        printf("  m              - Toggle live monitoring\n");
    }
    else if (strcmp(cmd, "f") == 0)
    {
        if (parsed < 2)
        {
            printf("Error: Speed required. Example: f 0.2\n");
        }
        else
        {
            float target = arg1;
            Motor_Set_Speed(0.0f, target, 0.0f, target);
            printf("Command: Forward. M2/M4 target speed = %.2f m/s\n", target);
        }
    }
    else if (strcmp(cmd, "b") == 0)
    {
        if (parsed < 2)
        {
            printf("Error: Speed required. Example: b 0.2\n");
        }
        else
        {
            float target = arg1;
            Motor_Set_Speed(0.0f, -target, 0.0f, -target);
            printf("Command: Backward. M2/M4 target speed = -%.2f m/s\n", target);
        }
    }
    else if (strcmp(cmd, "s") == 0)
    {
        Motor_Stop(STOP_BRAKE);
        printf("Command: Stop. Motors braked.\n");
    }
    else if (strcmp(cmd, "pid") == 0)
    {
        if (parsed < 4)
        {
            printf("Error: Kp, Ki, Kd values required. Example: pid 1.2 0.3 0.1\n");
        }
        else
        {
            Motor_Update_PID_Parm(arg1, arg2, arg3);
            printf("Command: Set PID. Kp=%.3f, Ki=%.3f, Kd=%.3f\n", arg1, arg2, arg3);
        }
    }
    else if (strcmp(cmd, "p") == 0)
    {
        float kp, ki, kd;
        float s1, s2, s3, s4;
        Motor_Read_PID_Parm(&kp, &ki, &kd);
        Motor_Get_Speed(&s1, &s2, &s3, &s4);
        printf("\n--- Current Status ---\n");
        printf("  PID parameters : Kp=%.3f, Ki=%.3f, Kd=%.3f\n", kp, ki, kd);
        printf("  Motor 2 Encoder: %d | Speed: %.3f m/s\n", Encoder_Get_Count_M2(), s2);
        printf("  Motor 4 Encoder: %d | Speed: %.3f m/s\n", Encoder_Get_Count_M4(), s4);
    }
    else if (strcmp(cmd, "m") == 0)
    {
        g_monitor_active = !g_monitor_active;
        printf("Command: Live monitoring %s\n", g_monitor_active ? "ENABLED" : "DISABLED");
    }
    else
    {
        printf("Unknown command: %s. Type 'h' for help.\n", cmd);
    }
}

// WebSocket CLI Callback Forwarder
static void web_websocket_cli_callback(const char *cmd_line)
{
    ESP_LOGI(TAG, "Executing WebSocket command: %s", cmd_line);
    process_cli_command(cmd_line);
    printf("\nbot> %s", g_input_buf);
    fflush(stdout);
}

// Task to periodically print motor statuses
void Monitor_Task(void *arg)
{
    float speed_m1, speed_m2, speed_m3, speed_m4;
    float p, i, d;

    while (1)
    {
        // 1. Fetch real-time data unconditionally
        Motor_Get_Speed(&speed_m1, &speed_m2, &speed_m3, &speed_m4);
        int enc_m2 = Encoder_Get_Count_M2();
        int enc_m4 = Encoder_Get_Count_M4();
        Motor_Read_PID_Parm(&p, &i, &d);

        char log_buf[160];
        snprintf(log_buf, sizeof(log_buf), 
                 "[MON] M2: Speed=%5.2f m/s, Enc=%d | M4: Speed=%5.2f m/s, Enc=%d (Kp=%.2f Ki=%.2f Kd=%.2f)",
                 speed_m2, enc_m2, speed_m4, enc_m4, p, i, d);

        // 2. Output to Serial Monitor only if active
        if (g_monitor_active)
        {
            // Clear the current line (which has "bot> [typing]")
            printf("\r\33[2K");
            // Print the monitoring data with a newline
            printf("%s\n", log_buf);
            // Restore the prompt and what was being typed
            printf("bot> %s", g_input_buf);
            fflush(stdout);
        }

        // 3. Always Broadcast to Web Dashboard via WebSocket in background
        web_server_send_log(log_buf, strlen(log_buf));

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// Task to handle UART terminal commands
void Console_Task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(500)); // Wait for logs to settle

    printf("\n============================================\n");
    printf("   ESP32-S3 Balance Bot Motor Controller CLI \n");
    printf("============================================\n");
    printf("Available Commands:\n");
    printf("  f <speed>      : Move forward at target speed (m/s) (e.g., f 0.2)\n");
    printf("  b <speed>      : Move backward at target speed (m/s) (e.g., b 0.2)\n");
    printf("  s              : Stop both Motor 2 and Motor 4 (Brake)\n");
    printf("  pid <p> <i> <d>: Set PID gains (e.g., pid 1.2 0.3 0.1)\n");
    printf("  p              : Print current motor settings and status\n");
    printf("  m              : Toggle periodic monitoring ON/OFF\n");
    printf("  h or help      : Show this help menu\n");
    printf("============================================\n\n");

    printf("bot> ");
    fflush(stdout);

    while (1)
    {
        int c = getchar();
        if (c == EOF || c < 0)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        // Process Enter key
        if (c == '\n' || c == '\r')
        {
            if (g_input_idx == 0)
            {
                printf("\nbot> ");
                fflush(stdout);
                continue;
            }

            putchar('\n');
            fflush(stdout);

            char line[128];
            strncpy(line, g_input_buf, sizeof(line) - 1);
            line[sizeof(line) - 1] = '\0';

            // Reset input buffer
            memset(g_input_buf, 0, sizeof(g_input_buf));
            g_input_idx = 0;

            // Strip newline characters
            line[strcspn(line, "\r\n")] = 0;

            process_cli_command(line);

            printf("\nbot> ");
            fflush(stdout);
        }
        // Handle Backspace & Delete keys
        else if (c == '\b' || c == 127)
        {
            if (g_input_idx > 0)
            {
                g_input_idx--;
                g_input_buf[g_input_idx] = '\0';
                printf("\b \b");
                fflush(stdout);
            }
        }
        // Handle character input
        else
        {
            if (g_input_idx < sizeof(g_input_buf) - 1)
            {
                g_input_buf[g_input_idx++] = (char)c;
                g_input_buf[g_input_idx] = '\0';
                putchar(c);
                fflush(stdout);
            }
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Initializing ESP32-S3 Balance Bot... (Version: %s)", APP_VERSION);

    // Initialize NVS Flash (required for WiFi and settings)
    Flash_Init();

    // Initialize Wi-Fi and Web server stack on Core 0
    web_server_init();
    web_server_set_cli_callback(web_websocket_cli_callback);

    // Initialize Motor Control Subsystem (Only M2 & M4 will be active, runs on Core 1)
    Motor_Init();

    // Create Command Line Task on Core 0
    xTaskCreatePinnedToCore(Console_Task, "Console_Task", 1024 * 4, NULL, 5, NULL, 0);

    // Create Live Monitoring Task on Core 0
    xTaskCreatePinnedToCore(Monitor_Task, "Monitor_Task", 1024 * 4, NULL, 4, NULL, 0);

    ESP_LOGI(TAG, "Initialization Complete.");
}
