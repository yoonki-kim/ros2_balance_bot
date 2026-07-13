# 2개의 모터(M2, M4) 제어 및 CLI 모니터링 시스템 구현 계획

이 계획은 모터 1(M1)과 모터 3(M3)의 하드웨어 리소스(GPIO, PCNT 등) 할당을 비활성화하고, 모터 2(M2)와 모터 4(M4)만을 활성화하여 닫힌 루프(Closed-loop) PID 제어를 수행하는 시스템을 구축하는 계획입니다. 또한 사용자가 UART 터미널을 통해 실시간으로 속도 명령을 전달하고 모터의 속도 및 PID 피드백 상태를 모니터링할 수 있는 대화형 CLI(Command Line Interface)를 개발합니다.

## 제안된 변경 사항

---

### [Component: Driver Level]
불필요한 모터(M1, M3)에 대한 하드웨어 핀 점유 및 주변장치(PWM, PCNT) 초기화를 건너뛰고, Null 참조 크래시를 방지하기 위한 안전 코드를 추가합니다.

#### [MODIFY] pwm_motor.c
- `PwmMotor_Init()`에서 `PwmMotor_Init_M1()` 및 `PwmMotor_Init_M3()` 호출 제거 (M2, M4만 하드웨어 초기화)
- `PwmMotor_Set_Speed_M1()`, `PwmMotor_Set_Speed_M3()`, `PwmMotor_Stop()` 등의 함수 내부에 `motor_m1 == NULL` 또는 `motor_m3 == NULL`인 경우 함수를 즉시 리턴하는 예외 처리 추가

#### [MODIFY] encoder.c
- `Encoder_Init()`에서 `Encoder_M1_Init()` 및 `Encoder_M3_Init()` 호출 제거 (M2, M4만 PCNT 초기화)
- `Encoder_Get_Count_M1()` 및 `Encoder_Get_Count_M3()` 함수 내부에 `encoder_unit_m1 == NULL` / `encoder_unit_m3 == NULL` 검사를 추가하여 0을 안전하게 반환하도록 수정

---

### [Component: Controller Level]
하위 모터 드라이버 및 엔코더가 활성화된 모터에 대해서만 PID 제어를 수행하도록 제어 루프를 변경합니다.

#### [MODIFY] motor.c
- `Motor_Task()`에서 PID 제어용 블록(`pid_motor[i]`)을 생성할 때 M2(index 1)와 M4(index 3)만 생성하고 M1, M3은 `NULL`로 설정
- `Motor_PID_Ctrl()` 루프 내에서 `pid_motor[i] == NULL`인 경우 계산 및 제어 명령 송신을 건너뛰도록(continue) 제외 처리 추가

---

### [Component: Application Level]
사용자의 CLI 입력을 처리하고 상호작용 및 주기적인 모니터링을 출력하는 메인 프로그램을 구현합니다.

#### [MODIFY] main.c
- **Interactive UART CLI 구현 (Console_Task)**
  - 표준 입력(`stdin`)을 통해 사용자의 엔터 입력을 기반으로 문자열을 획득합니다.
  - 다음 명령어들을 지원합니다.
    - `h` 또는 `help`: 명령어 설명서 출력
    - `f <speed>`: 전진 (M2, M4 속도를 양의 `<speed>` m/s로 설정, M1/M3은 미사용)
    - `b <speed>`: 후진 (M2, M4 속도를 음의 `<speed>` m/s로 설정)
    - `s`: 정지 (속도 0.0 m/s 설정 및 브레이크 정지)
    - `pid <p> <i> <d>`: M2 및 M4의 PID 파라미터(Kp, Ki, Kd) 동적 변경
    - `m`: 실시간 피드백 모니터링 토글 (ON/OFF)
    - `p`: 현재 설정된 속도 타겟 및 PID 파라미터 상태 출력
- **Periodic Monitoring (Monitor_Task)**
  - 모니터링이 활성화된 상태(`g_monitor_active == true`)일 때, 500ms 주기로 M2와 M4의 **목표 속도(Target)**, **현재 측정 속도(Current)**, **엔코더 펄스 수(Ticks)**, **PID 출력값(PWM duty)**을 직관적인 텍스트 형태로 터미널에 실시간 출력합니다.

---

## 검증 계획

### 수동 검증
1. **빌드 검증**: `idf.py build`를 통해 코드 컴파일 에러 유무 확인
2. **동적 파라미터 제어**: 터미널에 `f 0.5`, `b 0.5`, `s`를 번갈아 입력하여 모터 제어 및 인가 확인
3. **PID 변경 검증**: `pid 1.2 0.3 0.1` 형식으로 입력하여 PID 파라미터가 실시간으로 갱신되는지 확인
4. **모니터링 피드백 검증**: `m`을 입력하여 M2, M4 속도 및 엔코더 변화량이 실시간으로 출력되는지 확인 및 바퀴를 수동으로 회전시켜 엔코더가 정상 동작하는지 테스트
