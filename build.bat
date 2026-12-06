@echo off
setlocal enabledelayedexpansion

if exist vendor\lua\lua.h (
    set LUA_SRC=vendor\lua
) else if exist ..\lua_simple_print\lua\lua.h (
    set LUA_SRC=..\lua_simple_print\lua
) else if exist ..\lua_c_example\vendor\lua-5.4.7\src\lua.h (
    set LUA_SRC=..\lua_c_example\vendor\lua-5.4.7\src
) else (
    echo Could not find Lua 5.4 C source directory.
    exit /b 1
)

set OUT_DIR=build\lua
if not exist %OUT_DIR% mkdir %OUT_DIR%

echo Compiling Lua 5.4 objects from %LUA_SRC%...
set LUA_OBJS=
for %%f in (%LUA_SRC%\*.c) do (
    set "NAME=%%~nf"
    if /I not "!NAME!"=="lua" if /I not "!NAME!"=="luac" (
        gcc -O2 -c "%%f" -I"%LUA_SRC%" -o "%OUT_DIR%\!NAME!.o"
        if errorlevel 1 exit /b 1
        set "LUA_OBJS=!LUA_OBJS! %OUT_DIR%\!NAME!.o"
    )
)

echo Building esp_led_sim.exe (C + Lua 5.4 + Win32)...
gcc -O2 -Wall -Wextra -Iinclude -I"%LUA_SRC%" src\gpio_sim.c src\app_main.c !LUA_OBJS! -o esp_led_sim.exe -lgdi32 -luser32 -static
if errorlevel 1 exit /b 1

echo Built esp_led_sim.exe successfully!
