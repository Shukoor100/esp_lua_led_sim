# ESP-IDF 4-LED + 4-Switch GPIO Simulator (C + Lua 5.4 / Windows GUI)

A lightweight Windows GUI simulator providing two interactive windows for prototyping ESP-IDF-style GPIO logic in Lua 5.4:

1. **4-LED Output Window** (`GPIO 2`, `GPIO 4`, `GPIO 5`, `GPIO 18`)
2. **4-Switch Input Window** (`GPIO 19`, `GPIO 21`, `GPIO 22`, `GPIO 23`)

Lua 5.4 runs in a background thread and interacts with the GUI through ESP-IDF-style GPIO bindings (`gpio_set_direction`, `gpio_get_level`, `gpio_set_level`, `delay_ms`).

## Project Structure
- `include/esp_sim.h` — ESP-IDF-style GPIO interface for LED output pins and switch input pins.
- `src/esp_sim.c` — Win32 double-buffered GUI creating two windows:
  - **LED window:** `Pause Blink` / `Resume Blink`, `All LEDs Off`, and manual LED toggling when paused.
  - **Switch window:** 4 switch controls with `Mode: Toggle Switch` / `Mode: Momentary Push` and `All Switches Off`.
- `src/app_main.c` — Registers GPIO constants and functions in Lua 5.4 and executes `blink.lua` (or a script path passed via `argv[1]`).
- `blink.lua` — Example script that polls all 4 switch pins every 50 ms (`gpio_get_level`) and mirrors their states to the 4 LEDs (`gpio_set_level`).
- `vendor/lua-5.4.7/` — Vendored Lua 5.4.7 C sources.
- `build.bat` — Builds `esp_led_sim.exe` using MinGW `gcc`.

## Lua API
- **Output pins:** `GPIO_NUM_2`, `GPIO_NUM_4`, `GPIO_NUM_5`, `GPIO_NUM_18`
- **Input switch pins:** `GPIO_NUM_19`, `GPIO_NUM_21`, `GPIO_NUM_22`, `GPIO_NUM_23`
- **Modes:** `GPIO_MODE_DISABLE`, `GPIO_MODE_INPUT`, `GPIO_MODE_OUTPUT`
- **Functions:**
  - `gpio_set_direction(pin, mode)` -> `esp_err_t`
  - `gpio_set_level(pin, level)` -> `esp_err_t`
  - `gpio_get_level(pin)` -> `0` or `1`
  - `delay_ms(ms)`
  - `is_running()` -> `true` while simulator windows are open

## Prerequisites
- Windows with MinGW (`gcc` on `PATH`)
- Lua 5.4.7 is vendored under `vendor/lua-5.4.7/` — no separate Lua installation required.

## Build & Run
```bat
build.bat
esp_led_sim.exe
```

You can also pass a custom Lua script path as an argument:

```bat
esp_led_sim.exe path\to\script.lua
```
