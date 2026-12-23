# 프로젝트 세션 작업 이력 (Session History)

이 문서는 Antigravity를 통한 각 세션별 작업 내용, 결정 사항, 변경 파일 및 향후 수행할 작업을 날짜 및 시간순으로 누적 기록하는 문서입니다.  
**새로운 세션이 시작되면 본 문서와 [docs/project_status.md](./project_status.md)를 가장 먼저 확인하여 컨텍스트를 파악하고 작업을 이어갑니다.**

---

## 📋 문서 개정/수정 이력 (Revision History)

| 버전 (Rev) | 개정/수정 일자 | 작성자 | 주요 변경 내역 (Change Description) |
| :---: | :---: | :---: | :--- |
| **Rev 1.4** | 2026-12-23 | Antigravity AI | • `v0.1.4` 웹 시리얼 콘솔 개선 빌드·사용자 직접 Web OTA 성공 검증 및 `main` 커밋·푸시 완료 |
| **Rev 1.3** | 2026-12-23 | Antigravity AI | • 세션 2 최종 완료 (`v0.1.2` USB 플래싱 및 `v0.1.3` 무선 OTA·`ota_1` 부팅·10 Hz WS 모니터링 종단간 검증 완료) |
| **Rev 1.2** | 2026-12-23 | Antigravity AI | • 세션 2 추가 작업 기록 (`v0.1.0` 실물 브링업 로그 검증 및 `v0.1.1` Wi-Fi/Captive Portal/UART 패치 빌드 완료) |
| **Rev 1.1** | 2026-12-23 | Antigravity AI | • 세션 2 기록 추가 (`v0.1.0` 밸런싱 로봇 통합 펌웨어 Phase 1~3 구현 및 0-Warning 빌드 검증 완료) |
| **Rev 1.0** | 2026-12-23 | Antigravity AI | • 표준 AI 협업 규칙 적용에 따른 `docs/session_history.md` 최초 생성<br/>• 이전 `v0.0.1` 기준선 요약 및 세션 1(협업 규칙 정비) 이력 기록 |

---

## 📌 [기준선 / 이전 세션 요약] `v0.0.1` 완료 상태

* **상세 인계 원문:** [docs/session_summary.md](./session_summary.md)
* **주요 완료 성과:**
  * M2/M4 전용 Closed-loop PID 모터 제어 구축 및 M1/M3 비활성화/NULL 안전 처리
  * [components/encoder/encoder.c](../components/encoder/encoder.c) `Encoder_Get_Count_M2()`/`M4()` 부호 반전 극성 패치 완료
  * 듀얼 코어 아키텍처 적용 (Core 1: `Motor_Task`, Core 0: Wi-Fi/HTTPD/DNS/WebSocket/CLI/Monitor)
  * ESPHome 스타일 Captive Portal(`ESP32_BalanceBot`), 다크 모드 웹 대시보드(2채널 Canvas 그래프, PID 튜닝, Web OTA, ANSI 컬러 웹 터미널) 구축
  * 4MB Dual OTA 파티션(`ota_0`/`ota_1` 각 1.81MB) 개량 및 `idf.py build` 0-Warning 검증 (923 KB)
  * `main/main.c` `APP_VERSION` (`v0.0.1`) 및 커밋 프리픽스 버전 관리 체계 도입

---

## 📅 [2026-12-23] 세션 1 (19:44 ~ 19:50)

### 1. 작업 개요
* **프로젝트명:** `ros2_balance_bot` (ESP32-S3 밸런싱 로봇)
* **주요 목표:**
  1. 루트의 [AI_협업_표준_규칙_및_초기화_가이드.md](../AI_협업_표준_규칙_및_초기화_가이드.md)를 `ros2_balance_bot` 임베디드/로보틱스 특성에 맞게 반영하여 [.agents/AGENTS.md](../.agents/AGENTS.md) 정비
  2. 세션 연속성 관리를 위한 [docs/project_status.md](./project_status.md) 및 [docs/session_history.md](./session_history.md) 구축
  3. [.gitignore](../.gitignore) 표준 제외 규칙 병합 및 Git 한글 경로 설정(`core.quotepath false`) 적용

---

### 2. 세부 작업 및 결정 내역
* **프로젝트 맞춤형 규칙 통합 ([.agents/AGENTS.md](../.agents/AGENTS.md)):**
  * 표준 가이드 Tier 1(코어 6대 규칙) 및 Tier 2(근거 기반 검증, SSOT 동기화, 기술 대안 비교, 정량 마진, Git 위생) 전면 반영
  * 기존 프로젝트 고유 규칙 4종(ESP-IDF `get_idf` 빌드, M2/M4 활성 및 M1/M3 비활성화 제약, `APP_VERSION` 및 커밋 프리픽스 정책) 100% 보존 및 macOS/Linux 포트 안내 보완
  * 공장 자동화 전장(IEC/SkyCAD) 및 불필요한 폴더 구조(`01_요구사항`~`05_부품발주`)는 제외하고 듀얼 코어 분리·HAL/파라미터 외부화 등 임베디드 특화 규칙으로 대체
* **현황 및 세션 이력 체계 구축:**
  * 기존 [docs/session_summary.md](./session_summary.md)는 비파괴 원칙에 따라 유지하고 핵심 상태와 Next Steps를 [docs/project_status.md](./project_status.md)로 이관
  * 불필요한 빈 폴더(`scratch/`, `docs/images/` 등)는 사용자 요청에 따라 사전 생성하지 않고 필요 시 생성하도록 규칙화
  * [AI_협업_표준_규칙_및_초기화_가이드.md](../AI_협업_표준_규칙_및_초기화_가이드.md)는 루트에 그대로 유지
* **저장소 위생 정비:**
  * [.gitignore](../.gitignore)에 기존 ESP-IDF 제외 항목을 유지하면서 `scratch/`, 임시 파일(`~$*`, `*.tmp`), Python 캐시, OS/IDE 메타데이터, `.env` 등 병합
  * `git config core.quotepath false` 적용

---

### 3. 주요 산출물 및 변경 파일 목록
| 파일 경로 | 구분 | 설명 |
| :--- | :---: | :--- |
| [.agents/AGENTS.md](../.agents/AGENTS.md) | 수정 | `ros2_balance_bot` 맞춤형 통합 AI 협업 규칙 |
| [docs/project_status.md](./project_status.md) | 신규 | 프로젝트 종합 현황, 파티션/컴포넌트/아키텍처 사양 및 Action Items |
| [docs/session_history.md](./session_history.md) | 신규 | 날짜/시간별 세션 작업 히스토리 (본 문서) |
| [.gitignore](../.gitignore) | 수정 | ESP-IDF 기존 규칙 + 표준 협업 제외 규칙 병합 |

---

### 4. 다음 세션 시작 시 즉시 착수할 작업 (Next Action Items)
- [x] **1. 보드 사양서·사진 교차 검증 및 밸런싱 제어 개발계획 수립 (세션 2 완료)**
- [x] **2. Phase 1~3 통합 펌웨어(`v0.1.0`) 구현 및 빌드 검증 (세션 2 완료)**

---

## 📅 [2026-12-23] 세션 2 (20:13 ~ 20:38)

### 1. 작업 개요
* **목표 버전:** `v0.1.0`
* **확정 요구사항:**
  1. 실제 좌우 모터 연결 채널은 **Motor 2 (M2) & Motor 4 (M4)** (M1/M3 비활성 유지)
  2. 실제 바퀴 지름 **`68.0 mm`** (둘레 `213.63 mm`, `0.2054 mm/count`)
  3. 기존 `components/` 라이브러리는 원본을 전혀 수정하지 않고 참조·재사용하며, 신규/개선 코드는 별도 컴포넌트 폴더에 격리 관리
  4. Phase 1 + Phase 2 + Phase 3 통합 구현(자립 밸런싱 제어기 + 10 Hz 웹 대시보드 + 안전 OTA) 및 `idf.py build` 검증

---

### 2. 세부 작업 내역
* **신규 격리 컴포넌트 4종 구현 (기존 `components/` 100% 비수정 유지 확인):**
  * `components/balance_imu/` (`balance_imu.h`, `balance_imu.c`): I2C0 400 kHz 기반 ICM-42670-P 12B 단일 버스트 리드, `±500 dps`, 53 Hz LPF, 비치명 초기화 + 부팅 자이로 바이어스 캘리브레이션(300샘플), 1차 상보 필터, `inv_imu` weak hook 적용
  * `components/balance_motor/` (`balance_motor.h`, `balance_motor.c`): M2(`GPIO16/15`)·M4(`GPIO13/14`) 전용 10-bit LEDC 20 kHz PWM, 연속 데드존 보상(기본 40 tick), 기존 `encoder` 재사용 및 `m2_sign`/`m4_sign` 통합
  * `components/balance_ctrl/` (`balance_ctrl.h`, `balance_ctrl.c`, `balance_nvs.h`, `balance_nvs.c`): Core 1 200 Hz(5 ms) 캐스케이드 제어기(50 Hz 속도 PI → 200 Hz 직립 PD), 상태 머신(`DISARMED`/`CALIBRATING`/`WAIT_UPRIGHT`/`BALANCING`/`FALLEN`/`MANUAL_TEST`), 낙상 차단(`±35°`), `bal_cfg` NVS 영구 저장
  * `components/balance_web/` (`balance_web.h`, `balance_web.c`, `balance_dashboard_html.h`): Wi-Fi STA/Captive Portal AP, 10 Hz WebSocket JSON 텔레메트리, Dual Canvas 그래프, 파라미터 튜닝/NVS 저장/M2·M4 극성 테스트 UI, **OTA 시작 시 `ForceDisarm()` 안전 인터락** 및 `esp_ota_abort()`, Core 0/재진입 차단 `safe_ws_vprintf`
* **메인 앱 통합 (`main/CMakeLists.txt`, `main/main.c`):**
  * `APP_VERSION "v0.1.0"` 상향, `REQUIRES` 명시 지정으로 레거시 컴포넌트 링크 배제
  * `esp_ota_mark_app_valid_cancel_rollback()` 롤백 방지 확인, `KEY1`(`GPIO42`) 단타 ARM/DISARM·장타 캘리브레이션, `LED`(`GPIO45`) 상태 패턴, 10 Hz `Telemetry_Task`, 확장 UART CLI(`Console_Task`) 구현
* **빌드 검증 (ESP-IDF v5.3.4, macOS `~/.zshrc` `get_idf`):**
  * 명령: `zsh -i -c "get_idf && idf.py build"`
  * 결과: **0-Error, 0-Warning** 통과
  * `build/main.bin`: **`0xEC150` (966,992 B ≈ 944.3 KB)** / `ota_0` `0x1D0000` (1,856 KB) 대비 **50.9% 점유**, **`0xE3EB0` (49.1%) 여유**
  * `git status --short` 확인 결과 기존 `components/` 폴더 변경 **0건**
* **문서화:**
  * [docs/261223-01_밸런싱_로봇_펌웨어_개발계획서.md](./261223-01_밸런싱_로봇_펌웨어_개발계획서.md) 신규 작성
  * [docs/project_status.md](./project_status.md) `Rev 1.1` 최신화

---

### 3. 변경 및 생성 파일 목록
| 파일 경로 | 구분 | 설명 |
| :--- | :---: | :--- |
| `components/balance_imu/` | 신규 | ICM-42670-P 저지연 드라이버 및 상보 필터 |
| `components/balance_motor/` | 신규 | M2/M4 전용 10-bit LEDC PWM + `encoder` 래퍼 |
| `components/balance_ctrl/` | 신규 | Core 1 200 Hz 밸런싱 제어기 + NVS 영구 저장 |
| `components/balance_web/` | 신규 | 10 Hz JSON 웹 대시보드 + Captive Portal + 안전 OTA |
| [main/CMakeLists.txt](../main/CMakeLists.txt) | 수정 | 신규 컴포넌트 명시 링크 (레거시 링크 제외) |
| [main/main.c](../main/main.c) | 수정 | `v0.1.0` 통합 앱, JSON/CLI 디스패처, KEY1/LED, OTA 검증 |
| [docs/261223-01_밸런싱_로봇_펌웨어_개발계획서.md](./261223-01_밸런싱_로봇_펌웨어_개발계획서.md) | 신규 | 설계·제어 수식·대안 비교·실물 튜닝 가이드 |
| [docs/project_status.md](./project_status.md) | 수정 | `v0.1.0` 현황 및 빌드 지표 최신화 |

---

### 4. 다음 세션 시작 시 즉시 착수할 작업 (Next Action Items)
- [x] **1. `v0.1.0` 유선 플래싱 및 실물 센서·루프 검증 (완료: `WHO_AM_I=0x67`, `Pitch=0.46° ±0.02°`, `loop=414 µs`)**
- [ ] **2. `v0.1.1` 플래싱(또는 OTA) 후 웹 대시보드(`http://192.168.10.100`) 정상 접속 및 `M2/M4 극성 & 방향 테스트`로 `m2s`/`m4s` · IMU `axis`/`isign` 확정 후 NVS 저장**
- [ ] **3. `dz`·`pitch_offset`·`akp`/`akd`·`vkp`/`vki` 순차 튜닝 후 전/후 보조 바퀴 제거하여 1분 이상 자립 및 외란 복원 검증**
- [ ] **4. `build/main.bin`을 웹 대시보드 OTA 영역에 업로드하여 자동 Disarm 및 무선 업데이트 검증**

---

### [추가 작업] `v0.1.0` 실물 브링업 및 `v0.1.1` 패치 (20:44 ~ 20:49)
* **실물 브링업 계측 (`v0.1.0`, `/dev/cu.usbserial-0001`):**
  * 파티션 테이블, `M2/M4` LEDC/PCNT 초기화, ICM-42670-P(`WHO_AM_I=0x67`) 및 자이로 바이어스(`[0.895, 0.209, 0.772] dps`) 모두 정상
  * 정지 `Pitch = 0.46° ± 0.02°`, Core 1 제어 루프 실행 시간 **`414 µs`** (5 ms 주기 대비 ~8.3% 점유, ~91.7% 여유)
  * `wifi:pm start, type: 1` 절전 모드로 인한 초기 DHCP 10초 타임아웃 및 STA IP(`192.168.10.100`) 획득 후 `s_dns_running=true` 잔류(Captive Portal 리다이렉트 충돌), UART 리셋 시 비인쇄 문자 혼입(`status`) 발견
* **`v0.1.1` 패치 내용:**
  * [components/balance_web/balance_web.c](../components/balance_web/balance_web.c): `esp_wifi_set_ps(WIFI_PS_NONE)`, STA 대기 `15000 ms`, `IP_EVENT_STA_GOT_IP`에서 `s_dns_running = false`, `is_captive_redirect()`에서 `s_sta_connected` 및 `s_ip_str` 허용, DNS 소켓 `SO_RCVTIMEO = 1s`
  * [main/main.c](../main/main.c): `APP_VERSION "v0.1.1"`, `Console_Task` ASCII 가시 문자 필터(`32..126`) 추가
* **빌드 검증:** `zsh -i -c "get_idf && idf.py build"` **0-Error, 0-Warning**, `build/main.bin` = **`0xEC370` (967,536 B ≈ 944.9 KB, 49.1% 여유)**

### [최종 완료] `v0.1.2` HTTP 431 수정 및 `v0.1.3` 무선 OTA · WS 모니터링 종단간 검증 (20:57 ~ 21:05)
* **원인 및 수정 (`v0.1.2`):**
  * `sdkconfig` `CONFIG_HTTPD_MAX_REQ_HDR_LEN=512` 초과로 Chrome WebSocket 업그레이드 요청이 `431`로 거절되던 문제 해결 → `2048` 상향 및 [sdkconfig.defaults](../sdkconfig.defaults) 고정
  * [components/balance_web/balance_web.c](../components/balance_web/balance_web.c): WS 송신 뮤텍스(`s_ws_send_mtx`), `s_ota_in_progress` 중 브로드캐스트 일시정지, `OTA_WITH_SEQUENTIAL_WRITES` 적용
  * [components/balance_web/include/balance_dashboard_html.h](../components/balance_web/include/balance_dashboard_html.h): 초기 버전 표기 `...`로 정리(실제 `cfg.ver`만 표시)
  * [main/main.c](../main/main.c): `APP_VERSION "v0.1.2"` → 무선 OTA 검증용 `"v0.1.3"` 빌드 (`0xEC460`, 967,776 B, 49.1% 여유)
* **직접 실행 검증 결과:**
  * `v0.1.2` USB 플래싱(`/dev/cu.usbserial-0001`): 성공, `STA connected. IP: 192.168.10.100`, `Gyro bias [0.588, 0.194, 0.786] dps`, `DISARMED | IMU: OK`
  * `v0.1.2` HTTP/WS 검증 (`scratch/ws_verify.py`, 815B Chrome형 헤더): `GET /` `200 OK`, `GET /ws` `101 Switching Protocols`, `cfg.ver="v0.1.2"`, `tel` 25건 / 2.5s (**10.0 Hz**)
  * `v0.1.3` 무선 OTA (`curl` Chrome형 헤더 → `POST http://192.168.10.100/ota`): **24초** 만에 `HTTP/1.1 200 OK` (`OTA Update Successful`)
  * `v0.1.3` 부팅 로그 검증: **`Loaded app from partition at offset 0x1f0000` (`ota_1`)**, `Starting ESP32-S3 Balance Bot v0.1.3`, `STA connected. IP: 192.168.10.100`, `Gyro bias [0.647, 0.219, 0.818] dps`
  * `v0.1.3` HTTP/WS 재검증: `GET /ws` `101 Switching Protocols`, `cfg.ver="v0.1.3"`, `tel` 23건 / 2.5s (**~9.2 Hz**), `Pitch=0.43°~0.45°`, `loop=421~528 µs`
  * *(참고: `browser` 서브에이전트에 `chrome_devtools` MCP 서버가 미연결되어 동일 Chrome형 헤더를 사용하는 `scratch/ws_verify.py` 및 `curl`로 검증 완료)*

### [완료] `v0.1.4` 웹 시리얼 콘솔 개선 및 사용자 직접 Web OTA 성공 (21:21 ~ 21:45)
* **변경 내용:**
  * [components/balance_web/include/balance_web.h](../components/balance_web/include/balance_web.h) · [balance_web.c](../components/balance_web/balance_web.c): `BalanceWeb_InitLogCapture()`, `BalanceWeb_LogText()`, `BalanceWeb_SendLogHistory()` 및 2 KB 부팅 로그 링버퍼(`s_log_ring`) 추가
  * [components/balance_web/include/balance_dashboard_html.h](../components/balance_web/include/balance_dashboard_html.h): `ws.onopen` 시 `연결 대기 중...` 정리 및 연결 안내 표시, 명령 에코(`> cmd`), 중복 개행 방지
  * [main/main.c](../main/main.c): `APP_VERSION "v0.1.4"`, `cli_printf()` UART+WS 동시 출력, `imu` 5 Hz 로그 WS 동시 브로드캐스트, `app_main()` 초반 `BalanceWeb_InitLogCapture()` 호출
  * [.gitignore](../.gitignore): `.cache/`, `.vscode/` 추가 (OS별 경로 충돌 및 인덱스 캐시 격리)
* **빌드 및 실물 검증:**
  * `zsh -i -c "get_idf && idf.py build"` **0-Error, 0-Warning**, `build/main.bin` = **`0xEC7A0` (968,608 B ≈ 945.9 KB, 49.0% 여유)**
  * **사용자 브라우저 직접 Web OTA 성공:** `v0.1.3` → **`v0.1.4`** 정상 전환 (`WS 연결됨`, `DISARMED`, `Pitch: 0.35°`, `Loop: 415 µs`, ANSI 컬러 부팅 로그 리플레이 확인)
* **환경 참고:** Node.js `v26.15.1` (`/usr/local/bin/npx`) 공식 `.pkg` 설치 완료 및 [~/.gemini/config/mcp_config.json] 등록 완료 (Antigravity 재로드 후 `Plugins > Installed > MCP Servers`에서 `chrome-devtools` 상태 확인 가능)
* **저장소 동기화:** `v0.1.4:` 프리픽스로 `main` 브랜치 커밋 및 `origin/main` 푸시 완료
