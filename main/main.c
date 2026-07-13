#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "motor.h"
#include "encoder.h"
#include "pwm_motor.h"

static const char *TAG = "MAIN";

// Global variable to control monitoring status
static bool g_monitor_active = false;

// Task to periodically print motor statuses
void Monitor_Task(void *arg)
{
    float speed_m1, speed_m2, speed_m3, speed_m4;
    float p, i, d;

    while (1)
    {
        if (g_monitor_active)
        {
            Motor_Get_Speed(&speed_m1, &speed_m2, &speed_m3, &speed_m4);
            int enc_m2 = Encoder_Get_Count_M2();
            int enc_m4 = Encoder_Get_Count_M4();
            Motor_Read_PID_Parm(&p, &i, &d);

            printf("\n[MON] M2: Speed=%5.2f m/s, Enc=%6d | M4: Speed=%5.2f m/s, Enc=%6d (Kp=%.2f Ki=%.2f Kd=%.2f)",
                   speed_m2, enc_m2, speed_m4, enc_m4, p, i, d);
            fflush(stdout);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// Task to handle UART terminal commands
void Console_Task(void *arg)
{
    char line[128];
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

    while (1)
    {
        printf("\nbot> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL)
        {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // Strip newline characters
        line[strcspn(line, "\r\n")] = 0;

        if (strlen(line) == 0)
        {
            continue;
        }

        char cmd[16];
        float arg1 = 0.0f, arg2 = 0.0f, arg3 = 0.0f;
        int parsed = sscanf(line, "%s %f %f %f", cmd, &arg1, &arg2, &arg3);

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
}

void app_main(void)
{
    ESP_LOGI(TAG, "Initializing ESP32-S3 Balance Bot...");

    // Initialize Motor Control Subsystem (Only M2 & M4 will be active)
    Motor_Init();

    // Create Command Line Task
    xTaskCreatePinnedToCore(Console_Task, "Console_Task", 1024 * 4, NULL, 5, NULL, 0);

    // Create Live Monitoring Task
    xTaskCreatePinnedToCore(Monitor_Task, "Monitor_Task", 1024 * 4, NULL, 4, NULL, 0);

    ESP_LOGI(TAG, "Initialization Complete.");
}
