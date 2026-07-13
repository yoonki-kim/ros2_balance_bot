# Project Context & Environment Settings

This document stores context-specific notes for the `ros2_balance_bot` project.

## Build Environment Requirements

> [!IMPORTANT]
> The ESP-IDF development environment must be loaded using the alias `get_idf` registered in the user's `~.bashrc` before compiling or building the project.

### Build Command
To compile the project, run:
```bash
bash -i -c "get_idf && idf.py build"
```

### Flash Command
To flash the firmware, run:
```bash
bash -i -c "get_idf && idf.py flash"
```
