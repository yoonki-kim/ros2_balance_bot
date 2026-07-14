# Antigravity Workspace Rules - ros2_balance_bot

## 1. Project Context & Environment
- This is an ESP32-S3 balancing robot project.
- Always load the ESP-IDF development environment using the alias `get_idf` before building or flashing.
  - Build command: `bash -i -c "get_idf && idf.py build"`
  - Flash command: `bash -i -c "get_idf && idf.py -p /dev/ttyUSB0 flash monitor"`

## 2. Motor Configuration State
- Only Motor 2 (M2) and Motor 4 (M4) are active and configured with closed-loop PID.
- Motor 1 (M1) and Motor 3 (M3) are disabled at the driver and controller level to conserve GPIO/PCNT resources. DO NOT re-initialize them without explicit instruction.

## 3. Session Resumption
- Upon starting a new session in this workspace, immediately read [docs/session_summary.md](file:///home/yoonki/esp/myWorks/ros2_balance_bot/docs/session_summary.md) to understand the current implementation status and next steps.

## 4. Version Control Policy
- Maintain an `APP_VERSION` macro in `main.c` (e.g., `#define APP_VERSION "v0.0.1"`).
- Always include a brief modification history comment above the version macro.
- When committing changes, the git commit message must be synced and prefixed with this version string (e.g., `git commit -m "v0.0.1: Your changes"`).
