#include <stdlib.h> // atoi
#include <string.h> // strcmp/strncmp
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "led.h"

static const char *TAG = "demo";

// 灯状态机
typedef enum
{
    LED_OFF = 0, // 灭
    LED_ON,      // 常量
    LED_Blink,   // 闪烁
} LED_StateMachine;

// 灯结构体
typedef struct
{
    /* data */
    int s_blink_period_ms;             // 灯的闪烁周期：0=停止闪烁
    volatile int s_blink_times;        // 灯闪烁次数(剩余次数；
    volatile LED_StateMachine s_state; // 灯状态 0 为灭，1为亮
} LED;

static LED led_0 = {0, 0, 0}; // 构建灯示例

static volatile int s_blink_period_ms = 0; // 0 停止闪烁；volatile：两任务共享，禁止寄存器缓存

/*
    函数功能：灯状态流转（根据命令改变灯状态）
    函数参数：灯状态机
    返回值：无
*/
static void ledstate_scan(LED_StateMachine *s_state)
{
    switch (*s_state)
    {
    case LED_OFF: // 灯灭

        break;
    case LED_ON: // 灯常亮
        /* code */
        break;
    case LED_Blink: // 灯闪烁
        /* code */
        break;
    default:
        break;
    }
}

/*
    函数功能：解析并执行一条完整命令
    函数参数：传入的命令
    返回值：无
*/
static void process_command(const char *line)
{
    if (strcmp(line, "blink stop") == 0)
    { // ★ 必须放在 "blink " 前缀之前！
        s_blink_period_ms = 0;
        led_set(false);
        ESP_LOGI(TAG, "已停止闪烁");
    }
    else if (strncmp(line, "blink ", 6) == 0)
    {                            // 前缀匹配
        int ms = atoi(line + 6); // 跳过 "blink " 取数字
        if (ms >= 20 && ms <= 5000)
        {
            s_blink_period_ms = ms;
            ESP_LOGI(TAG, "闪烁周期 %d ms", ms);
        }
        else
        {
            ESP_LOGW(TAG, "周期须在 20~5000 ms");
        }
    }
    else if (strcmp(line, "led on") == 0)
    {
        led_set(true);
        ESP_LOGI(TAG, "LED 已点亮");
    }
    else if (strcmp(line, "led off") == 0)
    {
        led_set(false);
        ESP_LOGI(TAG, "LED 已熄灭");
    }
    else if (strcmp(line, "status") == 0)
    {
        ESP_LOGI(TAG, "LED=%s, blink=%d ms",
                 led_get_state() ? "ON" : "OFF", s_blink_period_ms);
    }
    else
    {
        ESP_LOGW(TAG, "未知命令: %s", line); // 兜底，别让用户猜
    }
}

/* 后台灯任务：扫描灯的状态机并展示对应的状态 */
static void led_task(void *arg)
{
    while (1)
    {
    }
}

/* 收行 + 解析 + 执行 */
static void cmd_task(void *arg)
{
    uint8_t byte;
    char line[64];
    int idx = 0;

    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 2048, 0, 0, NULL, 0));

    while (1)
    {
        int r = uart_read_bytes(UART_NUM_0, &byte, 1, pdMS_TO_TICKS(20));
        if (r <= 0)
        {
            continue;
        }

        if (byte == '\r' || byte == '\n')
        {
            if (idx == 0)
            {
                continue;
            }
            line[idx] = '\0';

            /* ===== Step5 核心：解析并执行 ===== */
            process_command(line);
            /* ===== 解析结束 ===== */

            idx = 0;
        }
        else if (byte == 0x08 || byte == 0x7F)
        {
            if (idx > 0)
            {
                idx--;
            }
        }
        else if (idx < (int)sizeof(line) - 1)
        {
            line[idx++] = (char)byte;
        }
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "serial_led_demo 通关版！");
    led_init();

    xTaskCreate(cmd_task, "cmd_task", 4096, NULL, 5, NULL);   // 命令响应优先
    xTaskCreate(led_task, "blink_task", 4096, NULL, 4, NULL); // 闪烁不急
}