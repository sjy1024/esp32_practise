#include <ctype.h> // isspace
#include <errno.h> // ERANGE
#include <stdlib.h> // strtol
#include <string.h> // strcmp/strncmp
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "led.h"

static const char *TAG = "demo";

// 灯的工作模式
typedef enum
{
    LED_OFF = 0, // 灭
    LED_ON,      // 常亮
    LED_BLINK,   // 闪烁
} LED_State;

// 仅由 led_task 管理
typedef struct
{
    LED_State state;             //
    int blink_interval_ms;       // 每次翻转的间隔，0=停止闪烁
    TickType_t last_toggle_tick; // 上次翻转的时刻
} LED;

static LED led_0 = {.state = LED_OFF};

typedef enum
{
    CMD_LED_ON,
    CMD_LED_OFF,
    CMD_BLINK,
    CMD_BLINK_STOP,
    CMD_STATUS, // 输出工作模式、当前亮灭值和翻转间隔，不重置计时
} LED_CommandType;

typedef struct
{
    LED_CommandType type;
    int blink_interval_ms;
} LED_Command;

static QueueHandle_t s_led_queue;

/* 闪烁一步：只翻转一次并记录时刻，不在这里等待 */
static void led_blink_step(LED *led)
{
    led_set(!led_get_state());
    led->last_toggle_tick = xTaskGetTickCount();
}

/* 根据工作模式执行一次输出 */
static void ledstate_scan(LED *led)
{
    switch (led->state)
    {
    case LED_OFF:
        led_set(false);
        break;
    case LED_ON:
        led_set(true);
        break;
    case LED_BLINK:
        led_blink_step(led);
        break;
    }
}

/* 解析一行命令，通过队列交给 LED 任务执行 */
static void process_command(const char *line)
{
    LED_Command command = {0};

    if (strcmp(line, "blink stop") == 0)
    { // 必须放在 "blink " 前缀之前
        command.type = CMD_BLINK_STOP;
    }
    else if (strncmp(line, "blink ", 6) == 0)
    {
        const char *number = line + 6;
        char *end;
        errno = 0;
        long ms = strtol(number, &end, 10);

        if (end == number || errno == ERANGE)
        {
            ESP_LOGW(TAG, "无效参数：请输入 20~5000 的整数毫秒");
            return;
        }

        while (*end != '\0' && isspace((unsigned char)*end))
        {
            end++;
        }

        if (*end != '\0' || ms < 20 || ms > 5000)
        {
            ESP_LOGW(TAG, "无效参数：请输入 20~5000 的整数毫秒");
            return;
        }

        command.type = CMD_BLINK;
        command.blink_interval_ms = (int)ms;
    }
    else if (strcmp(line, "led on") == 0)
    {
        command.type = CMD_LED_ON;
    }
    else if (strcmp(line, "led off") == 0)
    {
        command.type = CMD_LED_OFF;
    }
    else if (strcmp(line, "status") == 0)
    {
        command.type = CMD_STATUS;
    }
    else
    {
        ESP_LOGW(TAG, "未知命令: %s", line);
        return;
    }

    if (xQueueSend(s_led_queue, &command, pdMS_TO_TICKS(100)) != pdPASS)
    {
        ESP_LOGW(TAG, "命令队列已满，请重试");
    }
}

/* LED 状态和输出只在这个任务中更新 */
static void led_task(void *arg)
{
    LED *led = &led_0;
    LED_Command command;

    while (1)
    {
        TickType_t wait_ticks = portMAX_DELAY;
        if (led->state == LED_BLINK)
        {
            TickType_t interval = pdMS_TO_TICKS(led->blink_interval_ms);
            TickType_t elapsed = xTaskGetTickCount() - led->last_toggle_tick;
            wait_ticks = elapsed < interval ? interval - elapsed : 0;
        }

        // 命令到来可立即唤醒任务；闪烁时只等到下次翻转
        if (xQueueReceive(s_led_queue, &command, wait_ticks) == pdPASS)
        {
            switch (command.type)
            {
            case CMD_LED_ON:
                led->state = LED_ON;
                led->blink_interval_ms = 0;
                ledstate_scan(led);
                ESP_LOGI(TAG, "LED 已点亮");
                break;
            case CMD_LED_OFF:
            case CMD_BLINK_STOP:
                led->state = LED_OFF;
                led->blink_interval_ms = 0;
                ledstate_scan(led);
                ESP_LOGI(TAG, "%s", command.type == CMD_BLINK_STOP ? "已停止闪烁" : "LED 已熄灭");
                break;
            case CMD_BLINK:
                led->state = LED_BLINK;
                led->blink_interval_ms = command.blink_interval_ms;
                led_set(false); // 先置灭，scan 翻转后必从"亮"开始，并重新计时
                ledstate_scan(led);
                ESP_LOGI(TAG, "闪烁翻转间隔 %d ms", led->blink_interval_ms);
                break;
            case CMD_STATUS:
                ESP_LOGI(TAG, "mode=%s, LED=%s, blink=%d ms",
                         led->state == LED_BLINK ? "BLINK" : (led->state == LED_ON ? "ON" : "OFF"),
                         led_get_state() ? "ON" : "OFF", led->blink_interval_ms);
                break;
            }
        }

        // status 等命令不会重置闪烁计时；持续收命令时也检查是否到期
        if (led->state == LED_BLINK &&
            (TickType_t)(xTaskGetTickCount() - led->last_toggle_tick) >=
                pdMS_TO_TICKS(led->blink_interval_ms))
        {
            ledstate_scan(led);
        }
    }
}

/* 收行 + 解析 + 投递命令 */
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

    s_led_queue = xQueueCreate(8, sizeof(LED_Command));
    if (s_led_queue == NULL)
    {
        ESP_LOGE(TAG, "LED 命令队列创建失败");
        return;
    }

    if (xTaskCreate(led_task, "led_task", 4096, NULL, 4, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "LED 任务创建失败");
        vQueueDelete(s_led_queue);
        s_led_queue = NULL;
        return;
    }
    if (xTaskCreate(cmd_task, "cmd_task", 4096, NULL, 5, NULL) != pdPASS)
    {
        ESP_LOGE(TAG, "命令任务创建失败");
    }
}