#include <stdio.h>

#include "gpio_sim.h"
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* --------------------------------------------------------------------------
 * Lua bindings for the ESP-IDF-style GPIO simulator API
 * -------------------------------------------------------------------------- */

/* Lua: gpio_set_direction(pin, mode) -> err */
static int l_gpio_set_direction(lua_State *L) {
    gpio_num_t  pin  = (gpio_num_t)luaL_checkinteger(L, 1);
    gpio_mode_t mode = (gpio_mode_t)luaL_checkinteger(L, 2);
    esp_err_t err = gpio_set_direction(pin, mode);
    lua_pushinteger(L, err);
    return 1;
}

/* Lua: gpio_set_level(pin, level) -> err */
static int l_gpio_set_level(lua_State *L) {
    gpio_num_t pin   = (gpio_num_t)luaL_checkinteger(L, 1);
    uint32_t   level = (uint32_t)luaL_checkinteger(L, 2);
    esp_err_t err = gpio_set_level(pin, level);
    lua_pushinteger(L, err);
    return 1;
}

/* Lua: gpio_get_level(pin) -> 0 or 1 */
static int l_gpio_get_level(lua_State *L) {
    gpio_num_t pin = (gpio_num_t)luaL_checkinteger(L, 1);
    lua_pushinteger(L, gpio_get_level(pin));
    return 1;
}

/* Lua: delay_ms(ms) */
static int l_delay_ms(lua_State *L) {
    lua_Integer ms = luaL_checkinteger(L, 1);
    if (ms > 0) {
        vTaskDelay(pdMS_TO_TICKS((uint32_t)ms));
    }
    return 0;
}

/* Lua: is_running() -> boolean */
static int l_is_running(lua_State *L) {
    lua_pushboolean(L, sim_is_running() ? 1 : 0);
    return 1;
}

static void register_gpio_constants(lua_State *L) {
    /* Output LED pins */
    lua_pushinteger(L, GPIO_NUM_2);  lua_setglobal(L, "GPIO_NUM_2");
    lua_pushinteger(L, GPIO_NUM_4);  lua_setglobal(L, "GPIO_NUM_4");
    lua_pushinteger(L, GPIO_NUM_5);  lua_setglobal(L, "GPIO_NUM_5");
    lua_pushinteger(L, GPIO_NUM_18); lua_setglobal(L, "GPIO_NUM_18");

    /* Input Switch pins */
    lua_pushinteger(L, GPIO_NUM_19); lua_setglobal(L, "GPIO_NUM_19");
    lua_pushinteger(L, GPIO_NUM_21); lua_setglobal(L, "GPIO_NUM_21");
    lua_pushinteger(L, GPIO_NUM_22); lua_setglobal(L, "GPIO_NUM_22");
    lua_pushinteger(L, GPIO_NUM_23); lua_setglobal(L, "GPIO_NUM_23");

    lua_pushinteger(L, GPIO_MODE_DISABLE); lua_setglobal(L, "GPIO_MODE_DISABLE");
    lua_pushinteger(L, GPIO_MODE_INPUT);   lua_setglobal(L, "GPIO_MODE_INPUT");
    lua_pushinteger(L, GPIO_MODE_OUTPUT);  lua_setglobal(L, "GPIO_MODE_OUTPUT");
}

static void register_gpio_api(lua_State *L) {
    register_gpio_constants(L);
    lua_register(L, "gpio_set_direction", l_gpio_set_direction);
    lua_register(L, "gpio_set_level",     l_gpio_set_level);
    lua_register(L, "gpio_get_level",     l_gpio_get_level);
    lua_register(L, "delay_ms",           l_delay_ms);
    lua_register(L, "is_running",         l_is_running);
}

void app_main(void) {
    const char *script = sim_get_script_path();

    lua_State *L = luaL_newstate();
    if (!L) {
        fprintf(stderr, "[LUA] Failed to create Lua state.\n");
        return;
    }

    luaL_openlibs(L);
    register_gpio_api(L);

    printf("[LUA] Running script: %s\n", script);
    fflush(stdout);

    if (luaL_dofile(L, script) != LUA_OK) {
        fprintf(stderr, "[LUA] Error: %s\n", lua_tostring(L, -1));
        fflush(stderr);
        lua_pop(L, 1);
    }

    lua_close(L);
}
