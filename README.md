# ESP-IDF 4-LED + 4-Switch GPIO Simulator (C + Lua 5.4 / Windows GUI)

A Windows GUI simulator with two separate windows:
1. **4-LED Output Window** (`GPIO 2`, `GPIO 4`, `GPIO 5`, `GPIO 18`)
2. **4-Switch Input Window** (`GPIO 19`, `GPIO 21`, `GPIO 22`, `GPIO 23`)

Lua 5.4 runs in a background thread and uses ESP-IDF-style GPIO functions (`gpio_set_direction`, `gpio_get_level`, `gpio_set_level`, `delay_ms`).

## Files
- `include/gpio_sim.h` — ESP-IDF-style GPIO interface for both LED output pins and Switch input pins.
- `src/gpio_sim.c` — Win32 double-buffered GUI creating two windows:
  - LED window with `Pause Blink` / `All LEDs Off`
  - Switch window with 4 push buttons simulating switches (`Mode: Toggle Switch` or `Mode: Momentary Push`, plus `All Switches Off`)
- `src/app_main.c` — Registers GPIO constants and functions in Lua 5.4 and runs `blink.lua` (or `argv[1]`).
- `blink.lua` — Polls all 4 switch pins every 50 ms (`gpio_get_level`) and sets the 4 LEDs (`gpio_set_level`).
- `build.bat` — Builds `esp_led_sim.exe` with MinGW `gcc`.

## Lua API Exposed by C
- Output pins: `GPIO_NUM_2`, `GPIO_NUM_4`, `GPIO_NUM_5`, `GPIO_NUM_18`
- Input switch pins: `GPIO_NUM_19`, `GPIO_NUM_21`, `GPIO_NUM_22`, `GPIO_NUM_23`
- Modes: `GPIO_MODE_DISABLE`, `GPIO_MODE_INPUT`, `GPIO_MODE_OUTPUT`
- `gpio_set_direction(pin, mode)`
- `gpio_set_level(pin, level)`
- `gpio_get_level(pin)` -> `0` or `1`
- `delay_ms(ms)`
- `is_running()` -> `true` while windows are open

## Build & Run
```bat
cd c:\Users\shuko\Projects\esp_led_sim
build.bat
esp_led_sim.exe
```
"# esp_lua_led_sim" 
