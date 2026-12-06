#ifndef GPIO_SIM_H
#define GPIO_SIM_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Minimal ESP-IDF compatible types and constants */
typedef int esp_err_t;
#define ESP_OK          0
#define ESP_ERR_INVALID_ARG 0x102

typedef enum {
    /* Output LED pins */
    GPIO_NUM_2  = 2,
    GPIO_NUM_4  = 4,
    GPIO_NUM_5  = 5,
    GPIO_NUM_18 = 18,

    /* Input Switch pins */
    GPIO_NUM_19 = 19,
    GPIO_NUM_21 = 21,
    GPIO_NUM_22 = 22,
    GPIO_NUM_23 = 23
} gpio_num_t;

typedef enum {
    GPIO_MODE_DISABLE = 0,
    GPIO_MODE_INPUT   = 1,
    GPIO_MODE_OUTPUT  = 2
} gpio_mode_t;

#define pdMS_TO_TICKS(ms) ((uint32_t)(ms))

/* Simulated ESP-IDF GPIO API */
esp_err_t gpio_set_direction(gpio_num_t gpio_num, gpio_mode_t mode);
esp_err_t gpio_set_level(gpio_num_t gpio_num, uint32_t level);
int       gpio_get_level(gpio_num_t gpio_num);

/* Simulated FreeRTOS delay (returns early if window is closing) */
void vTaskDelay(uint32_t ticks_ms);

/* Simulator lifecycle helper so app_main() can exit cleanly when window closes */
bool sim_is_running(void);

/* Script path passed via argv[1], or default "blink.lua" */
const char *sim_get_script_path(void);

/* Entry point implemented by src/app_main.c (just like ESP-IDF) */
void app_main(void);

#ifdef __cplusplus
}
#endif

#endif /* GPIO_SIM_H */
