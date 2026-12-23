# ros2_balance_bot 프로젝트 현황 요약

* **최종 업데이트 일자:** 2026-12-23
* **현재 펌웨어 버전:** `v0.1.4` ([main/main.c](../main/main.c)) — **사용자 브라우저 직접 Web OTA 및 웹 시리얼 콘솔 검증 완료** (`FW v0.1.4`, `WS 연결됨`, `Loop: 415 µs`, `Pitch: 0.35°`)
* **플랫폼 / 프레임워크:** ESP32-S3 (`esp32s3`, 4MB Flash) / ESP-IDF v5.3.4 (FreeRTOS Dual-Core)

---

## 📋 문서 개정/수정 이력 (Revision History)

| 버전 (Rev) | 개정/수정 일자 | 작성자 | 주요 개정 및 수정 내용 |
| :---: | :---: | :---: | :--- |
| **Rev 1.4** | 2026-12-23 | Antigravity AI | • `v0.1.4` 웹 시리얼 콘솔 개선 빌드 완료 (`cli_printf` UART+WS 동시 출력, 2 KB 부팅 로그 링버퍼 리플레이, `ws.onopen` 및 명령 에코, `imu` 웹 출력)<br/>• **사용자 브라우저 직접 Web OTA 성공 (`v0.1.3` → `v0.1.4`)** — `WS 연결됨`, `Loop: 415 µs`, `Pitch: 0.35°`, ANSI 부팅 로그 리플레이 확인 |
| **Rev 1.3** | 2026-12-23 | Antigravity AI | • `v0.1.2` HTTP 헤더 상한 상향(`CONFIG_HTTPD_MAX_REQ_HDR_LEN=2048`, `sdkconfig.defaults`), WS 송신 뮤텍스, `OTA_WITH_SEQUENTIAL_WRITES` 적용<br/>• **`v0.1.2` USB 플래시 → `v0.1.3` 무선 OTA(`ota_0` → `ota_1` `0x1F0000`) → `10 Hz` WS 모니터링 종단간 검증 완료** |
| **Rev 1.2** | 2026-12-23 | Antigravity AI | • `v0.1.1` 패치 반영 (`WIFI_PS_NONE`, STA IP 획득 시 Captive Portal 리다이렉트 해제, DNS 수신 타임아웃, UART 비인쇄 문자 필터)<br/>• 실물 보드(`v0.1.0`) 브링업 계측값 기록 (`WHO_AM_I=0x67`, `loop=414 µs`, `Pitch=0.46° ±0.02°`) 및 `v0.1.1` 빌드 용량(`0xEC370`) 갱신 |
| **Rev 1.1** | 2026-12-23 | Antigravity AI | • `v0.1.0` 자립 밸런싱 펌웨어 통합 구현(Phase 1~3) 반영<br/>• 확정 기구 사양 기입 (**M2 & M4 활성**, **바퀴 지름 `68.0 mm`**)<br/>• 기존 `components/` 비수정 격리 및 신규 `balance_imu`/`balance_motor`/`balance_ctrl`/`balance_web` 구조 반영<br/>• ESP-IDF v5.3.4 0-Warning 빌드 검증 결과 반영 (`0xEC150` / 944.3 KB, 49.1% 여유) |
| **Rev 1.0** | 2026-12-23 | Antigravity AI | • `AI_협업_표준_규칙_및_초기화_가이드.md` 기반 표준 현황 문서 초기 생성 (`v0.0.1` 기준선 이관) |

---

## 1. 프로젝트 개요
* **프로젝트명:** ESP32-S3 기반 밸런싱 로봇 펌웨어 (`ros2_balance_bot`)
* **저장소:** `git@github.com:yoonki-kim/ros2_balance_bot.git`
* **개발 목표:**
  1. 보드 내장 ICM-42670-P 6축 IMU와 좌우 2륜(M2/M4, **바퀴 지름 68mm**)만으로 전/후 보조 바퀴 없이 스스로 직립 유지 (`v0.1.0` 펌웨어 구현 완료)
  2. 실시간 10 Hz 웹 대시보드(Dual Canvas 그래프, 파라미터 튜닝, NVS 영구 저장, 극성 테스트) 및 안전 인터락 Web-based OTA (`v0.1.0` 완료)
  3. 향후 MS200 LiDAR 및 ROS 2 (`cmd_vel`/Odometry) 연동 확장

---

## 2. 주요 시스템 사양 요약

### (1) MCU, 플래시 파티션 및 빌드 리소스
* **MCU:** `ESP32-S3-WROOM-1U-N4R2` (Yahboom `YB-EET01-V1.0`, 4MB Flash)
* **파티션 테이블 ([partitions.csv](../partitions.csv)):** Factory 파티션 제거, Dual OTA 슬롯 확보

| 파티션명 | 타입 / 서브타입 | 크기 (Hex / 용량) | 비고 |
| :--- | :--- | :---: | :--- |
| `nvs` | `data` / `nvs` | `0x6000` (24 KB) | Wi-Fi(`storage`) 및 밸런싱 파라미터(`bal_cfg`) 저장 |
| `otadata` | `data` / `ota` | `0x2000` (8 KB) | 부팅 OTA 슬롯 메타데이터 |
| `phy_init` | `data` / `phy` | `0x1000` (4 KB) | RF PHY 초기화 데이터 |
| `ota_0` | `app` / `ota_0` | `0x1D0000` (1,856 KB) | OTA 애플리케이션 슬롯 0 |
| `ota_1` | `app` / `ota_1` | `0x1D0000` (1,856 KB) | OTA 애플리케이션 슬롯 1 |

* **최신 빌드 검증 (`v0.1.4`, ESP-IDF v5.3.4):**
  * 빌드 명령(macOS): `zsh -i -c "get_idf && idf.py build"` (`get_idf`는 `~/.zshrc`에 등록)
  * **결과:** **0-Error, 0-Warning** 클린 빌드 통과 (사용자 브라우저 직접 Web OTA 성공, `v0.1.4` 구동 중)
  * **바이너리 크기:** `0xEC7A0` (**968,608 B ≈ 945.9 KB**) / `ota_0`·`ota_1` 1,900,544 B (1,856 KB) 대비 **51.0% 점유**, 여유 마진 **`0xE3860` (49.0% free)**
* **종단간 실물 검증 (`v0.1.2` USB 플래싱 → `v0.1.3` 무선 OTA → 실시간 WS 모니터링):**
  * **Wi-Fi STA:** `Set ps type: 0` 적용 후 **약 1.1초 만에** `192.168.10.100` 연결
  * **HTTP / WebSocket:** 815B Chrome형 헤더 요청 → `GET /` **200 OK**, `GET /ws` **101 Switching Protocols** (HTTP `431` 완전 해소)
  * **실시간 텔레메트리:** `cfg` (`ver=v0.1.3`) 수신 및 `tel` **~10 Hz** 스트림 정상 (`Pitch=0.43°~0.45°`, `loop=421~528 µs`, `imu=1`, `DISARMED`)
  * **무선 OTA:** Chrome형 헤더 `POST /ota` **24초** → `HTTP 200 OK` → **`ota_1 (0x1F0000)`** 정상 부팅 및 `v0.1.3` 확인

### (2) 구동계 및 하드웨어 컴포넌트 구성
* **모터 채널 제약 (엄격 준수):**
  * **활성 채널:** **Motor 2 (M2: PWM `GPIO16/15`, Enc `GPIO47/48`)** 및 **Motor 4 (M4: PWM `GPIO13/14`, Enc `GPIO1/2`)**
  * **비활성 채널:** **Motor 1 (M1), Motor 3 (M3)** — 절대 미초기화
  * **바퀴 지름:** **`68.0 mm`** (둘레 `213.63 mm`, `1040 counts/rev` 기준 `0.2054 mm/count`)
* **신규 밸런싱 컴포넌트 (기존 `components/` 원본 100% 비수정 격리):**

| 구분 | 컴포넌트 | 역할 및 상태 |
| :--- | :--- | :--- |
| **신규 (활성)** | `components/balance_imu` | ICM-42670-P 12B 버스트 리드, `±500 dps`, 53 Hz LPF, 비치명 초기화 + 부팅 자이로 바이어스 캘리브레이션, 1차 상보 필터 |
| **신규 (활성)** | `components/balance_motor` | M2/M4 전용 10-bit LEDC 20 kHz PWM, 연속 데드존 보상, `encoder` 재사용 및 극성 부호(`m2s`, `m4s`) 통합 |
| **신규 (활성)** | `components/balance_ctrl` | Core 1 200 Hz 캐스케이드 제어(50 Hz 속도 PI → 200 Hz 직립 PD), 상태 머신, 낙상 차단(`±35°`), `balance_nvs`(`bal_cfg`) 영구 저장 |
| **신규 (활성)** | `components/balance_web` | Wi-Fi STA/Captive AP, 10 Hz JSON Dual Chart 대시보드(외부 CDN 없음), 안전 OTA 인터락(`ForceDisarm()`/`esp_ota_abort()`), 재진입 차단 `safe_ws_vprintf` |
| **재사용 (비수정)** | `encoder`, `i2c_master`, `inv_imu`, `flash`, `key` | 원본 유지 상태에서 신규 컴포넌트 및 `main`에서 참조·호출 |
| **보관 (비수정/미링크)** | `pwm_motor`, `motor`, `icm42670p`, `web_server`, `car_motion`, `lidar_ms200`, `uart`, `ring_buffer` | 레거시 참조용 원본 보존 (`main/CMakeLists.txt` 명시 `REQUIRES`로 링크 제외) |

### (3) 듀얼 코어 소프트웨어 아키텍처

```mermaid
flowchart LR
    subgraph C1["Core 1 : 실시간 제어 (Balance_Task, Pri 15, 200Hz / 5ms)"]
        IMU["balance_imu<br/>ICM-42670-P 12B Burst<br/>상보필터 (α=0.988)"]
        CTRL["balance_ctrl<br/>50Hz 속도 PI → 200Hz 직립 PD<br/>낙상차단 ±35°"]
        MOT["balance_motor<br/>LEDC 20kHz 10-bit (M2/M4)"]
        ENC["encoder (재사용)<br/>PCNT H2A/B, H4A/B"]
        IMU --> CTRL --> MOT
        ENC --> CTRL
    end

    subgraph C0["Core 0 : 통신 · 대시보드 · 안전 · CLI"]
        WS["balance_web<br/>Wi-Fi / Captive Portal / WS<br/>Safe OTA (Pre-OTA ForceDisarm)"]
        TEL["Telemetry_Task (10Hz)<br/>JSON 브로드캐스트 · KEY1 · LED"]
        CLI["Console_Task<br/>UART CLI (arm/s/cal/zero/test/set/save)"]
        NVS["balance_nvs (bal_cfg)<br/>파라미터 영구 저장"]
    end

    CTRL <-->|"Spinlock Snapshot"| TEL
    WS <-->|"10Hz JSON / 명령"| TEL
    WS -->|"OTA 시작 즉시 모터 차단"| CTRL
    CTRL <--> NVS
    CLI --> CTRL
```

---

## 3. 관련 기술 및 설계 산출물 목록
* [docs/261223-01_밸런싱_로봇_펌웨어_개발계획서.md](./261223-01_밸런싱_로봇_펌웨어_개발계획서.md) : `v0.1.0` 밸런싱 펌웨어 상세 설계·계획 및 실물 튜닝 가이드
* [docs/session_history.md](./session_history.md) : 세션별 작업 이력 및 다음 과제 누적 관리
* [docs/session_summary.md](./session_summary.md) : `v0.0.1` 완료 시점 초기 인계 문서 (아카이브 참조)
* [.agents/AGENTS.md](../.agents/AGENTS.md) : 워크스페이스 AI 협업 규칙
* [AI_협업_표준_규칙_및_초기화_가이드.md](../AI_협업_표준_규칙_및_초기화_가이드.md) : 표준 AI 협업 규칙 원본 가이드

---

## 4. 핵심 검토 및 다음 단계 작업 (Action Items)
1. [x] **USB 플래싱 & 무선 OTA & 웹 대시보드 모니터링 종단간 검증 (`v0.1.2` → `v0.1.3` `ota_1` 완료)**
2. [x] **사용자 직접 Web OTA 테스트 (`v0.1.4`):** `http://192.168.10.100` 업로드 → `FW v0.1.4` 부팅 로그 리플레이 및 `WS 연결됨` / `Loop: 415 µs` 화면 검증 완료
3. [ ] **보조 바퀴 장착 상태 Phase 1 실물 검증:** `M2/M4 극성 & 방향 테스트`로 양쪽 바퀴 전진 방향·엔코더 부호(`m2s`, `m4s`) 및 IMU Pitch 방향(`axis`, `isign`) 확정 후 NVS 저장
4. [ ] **자립 직립 튜닝 (Phase 4):** `dz`·`pitch_offset` 측정 → `akp`/`akd` 튜닝 → `vkp`/`vki` 투입 → **전/후 보조 바퀴 제거 후 1분 이상 직립 유지 및 외란 복원 검증**
5. [ ] **주행 및 ROS 2 확장 준비:** 웹 조이스틱 주행, `GPIO3` 배터리 전압 감시, 향후 `lidar_ms200`/micro-ROS 연동 검토
