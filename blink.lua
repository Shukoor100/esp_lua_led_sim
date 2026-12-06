-- Poll the 4 simulated switch inputs every 50 ms and mirror them to the 4 LEDs

local leds     = { GPIO_NUM_2,  GPIO_NUM_4,  GPIO_NUM_5,  GPIO_NUM_18 }
local switches = { GPIO_NUM_19, GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23 }

for i = 1, 4 do
    gpio_set_direction(leds[i], GPIO_MODE_OUTPUT)
    gpio_set_level(leds[i], 0)
    gpio_set_direction(switches[i], GPIO_MODE_INPUT)
end

print("[Lua] Following switch states every 50 ms...")

while is_running() do
    for i = 1, 4 do
        local state = gpio_get_level(switches[i])
        gpio_set_level(leds[i], state)
    end
    delay_ms(50)
end

for i = 1, 4 do
    gpio_set_level(leds[i], 0)
end
print("[Lua] Stopped.")
