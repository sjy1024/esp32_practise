#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// LED 引脚
#define PWM_LED_GPIO 2

// LEDC 硬件资源
#define PWM_MODE LEDC_LOW_SPEED_MODE
#define PWM_TIMER LEDC_TIMER_0
#define PWM_CHANNEL LEDC_CHANNEL_0

// PWM 输出参数  PWM_DUTY_COUNT：占空比
#define PWM_FREQ_HZ 1000
#define PWM_RESOLUTION_BITS 10
#define PWM_RESOLUTION LEDC_TIMER_10_BIT
/* #define PWM_DUTY_COUNT 512 */
#define PWM_DUTY_STEPS (1U << PWM_RESOLUTION_BITS)

// 呼吸灯呼吸速度
#define LED_BREATH_SPEED 25

static const char *TAG = "pwm_led";

static int PWM_DUTY_COUNT = 512;
static uint8_t PWM_flag = 0; // 标志位：0：代表应该加了  1：代表应该减了

/* 改变占空比，实现呼吸灯的效果 */
static void led_breath_task(void *arg)
{
    for (;;)
    {
        if (PWM_DUTY_COUNT < LED_BREATH_SPEED)
        {
            PWM_flag = 0;
        }
        else if (PWM_DUTY_COUNT > (PWM_DUTY_STEPS - LED_BREATH_SPEED))
        {
            PWM_flag = 1;
        }
        // 设置占空比，并使新设置生效。
        if (PWM_flag)
        {
            PWM_DUTY_COUNT -= LED_BREATH_SPEED;
        }
        else
        {
            PWM_DUTY_COUNT += LED_BREATH_SPEED;
        }
        ESP_ERROR_CHECK(ledc_set_duty(PWM_MODE, PWM_CHANNEL, PWM_DUTY_COUNT));
        ESP_ERROR_CHECK(ledc_update_duty(PWM_MODE, PWM_CHANNEL));
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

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

    // 配置通道：把定时器产生的 PWM 输出到 LED 引脚。
    ledc_channel_config_t channel_config = {
        .gpio_num = PWM_LED_GPIO,
        .speed_mode = PWM_MODE,
        .channel = PWM_CHANNEL,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = PWM_TIMER,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    // 创建任务实时改变占空比，实现呼吸灯效果
    if (xTaskCreate(led_breath_task, "led_breath_task", 4096, NULL, 6, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "命令任务创建失败");
    }

    ESP_LOGI(TAG, "GPIO%d: PWM %d Hz, duty %d/%u",
             PWM_LED_GPIO, PWM_FREQ_HZ, PWM_DUTY_COUNT, PWM_DUTY_STEPS);
}