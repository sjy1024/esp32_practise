#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO 2
#define PWM_FREQ_HZ 1000
#define PWM_DUTY 512

#define PWM_MODE LEDC_LOW_SPEED_MODE
#define PWM_TIMER LEDC_TIMER_0
#define PWM_CHANNEL LEDC_CHANNEL_0
#define PWM_RESOLUTION LEDC_TIMER_10_BIT

static const char *TAG = "pwm_led";

void app_main(void)
{
    // 配置定时器：决定 PWM 频率和占空比分辨率。
    ledc_timer_config_t timer_config = {
        .speed_mode = PWM_MODE,
        .duty_resolution = PWM_RESOLUTION,
        .timer_num = PWM_TIMER,
        .freq_hz = PWM_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    // 配置通道：把定时器产生的 PWM 输出到 GPIO2。
    ledc_channel_config_t channel_config = {
        .gpio_num = LED_GPIO,
        .speed_mode = PWM_MODE,
        .channel = PWM_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = PWM_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    // 设置占空比，并使新设置生效。
    ESP_ERROR_CHECK(ledc_set_duty(PWM_MODE, PWM_CHANNEL, PWM_DUTY));
    ESP_ERROR_CHECK(ledc_update_duty(PWM_MODE, PWM_CHANNEL));

    ESP_LOGI(TAG, "GPIO%d: PWM %d Hz, duty %d/1024",
             LED_GPIO, PWM_FREQ_HZ, PWM_DUTY);
}