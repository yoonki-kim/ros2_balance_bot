#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "stdbool.h"
#include "stdint.h"
#include "pwm_motor.h"

// Number of motors
#define MOTOR_MAX_NUM                   (4)
// Number of pulses generated per motor revolution: 13*20*4
#define MOTOR_ENCODER_CIRCLE            (1040)
// Wheel circumference, unit: mm
#define MOTOR_WHEEL_CIRCLE              (150.8)
// PID algorithm calculation period, unit: ms
#define MOTOR_PID_PERIOD                (10)
// Set maximum motor speed, unit: m/s.
#define MOTOR_MAX_SPEED                 (1.0)



void Motor_Init(void);
void Motor_Set_Speed(float speed_m1, float speed_m2, float speed_m3, float speed_m4);
void Motor_Get_Speed(float* speed_m1, float* speed_m2, float* speed_m3, float* speed_m4);
void Motor_Stop(bool brake);

void Motor_Update_PID_Parm(float pid_p, float pid_i, float pid_d);
void Motor_Read_PID_Parm(float* out_p, float* out_i, float* out_d);


#ifdef __cplusplus
}
#endif
