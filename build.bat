@echo off
setlocal enabledelayedexpansion
pushd "%~dp0"

set "LUA_SRC=vendor\lua-5.4.7\src"
set "OUT_DIR=build\lua"

if not exist "%LUA_SRC%\lua.h" (
    echo Error: Could not find Lua 5.4.7 sources in "%LUA_SRC%".
    popd
    exit /b 1
)

where gcc >nul 2>&1
if errorlevel 1 (
    echo Error: MinGW gcc was not found on PATH.
    popd
    exit /b 1
)

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

echo Compiling Lua 5.4.7 objects...
set "LUA_OBJS="
for %%f in ("%LUA_SRC%\*.c") do (
    set "NAME=%%~nf"
    if /I not "!NAME!"=="lua" if /I not "!NAME!"=="luac" (
        gcc -O2 -c "%%f" -I"%LUA_SRC%" -o "%OUT_DIR%\!NAME!.o"
        if errorlevel 1 (
            popd
            exit /b 1
        )
        set "LUA_OBJS=!LUA_OBJS! %OUT_DIR%\!NAME!.o"
    )
)

echo Building esp_led_sim.exe...
gcc -O2 -Wall -Wextra -Iinclude -I"%LUA_SRC%" src\esp_sim.c src\app_main.c !LUA_OBJS! -o esp_led_sim.exe -lgdi32 -luser32 -static
if errorlevel 1 (
    popd
    exit /b 1
)

echo Built esp_led_sim.exe successfully!
popd
