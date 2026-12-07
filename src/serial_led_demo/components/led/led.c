#include "led.h"
#include "driver/gpio.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_2

static bool s_led_state = false; // 软件记录引脚状态

// 初始化 led灯
void led_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    gpio_set_level(LED_GPIO, 0);
}

// 控灯
void led_set(bool on)
{
    s_led_state = on;
    gpio_set_level(LED_GPIO, (on ? 1 : 0));
}

// 获取灯引脚状态
bool led_get_state(void)
{
    return s_led_state;
}