#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "ring_buf.h"

static const char *TAG = "rb_test";

/* 总长 8，可用容量 7（浪费一格）——故意用小数组让回绕快速发生 */
#define BUF_SIZE 8

static int pass_count = 0;
static int fail_count = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        ESP_LOGI(TAG, "  PASS  %s", msg); \
        pass_count++; \
    } else { \
        ESP_LOGE(TAG, "  FAIL  %s", msg); \
        fail_count++; \
    } \
} while (0)

void app_main(void)
{
    uint8_t storage[BUF_SIZE];
    ring_buf_t rb;
    ring_buf_init(&rb, storage, BUF_SIZE);
    uint8_t b;

    ESP_LOGI(TAG, "===== ring buffer test (size=%d, capacity=%d) =====",
             BUF_SIZE, BUF_SIZE - 1);

    /* --- 1. 初始状态 --- */
    ESP_LOGI(TAG, "[1] initial state");
    CHECK(ring_buf_is_empty(&rb), "empty after init");
    CHECK(!ring_buf_is_full(&rb), "not full after init");
    CHECK(ring_buf_count(&rb) == 0, "count == 0");
    CHECK(!ring_buf_pop(&rb, &b), "pop on empty returns false");

    /* --- 2. 基本 FIFO --- */
    ESP_LOGI(TAG, "[2] basic FIFO");
    CHECK(ring_buf_push(&rb, 0xAA), "push 0xAA");
    CHECK(ring_buf_push(&rb, 0xBB), "push 0xBB");
    CHECK(ring_buf_push(&rb, 0xCC), "push 0xCC");
    CHECK(ring_buf_count(&rb) == 3, "count == 3");
    CHECK(ring_buf_pop(&rb, &b) && b == 0xAA, "pop -> 0xAA");
    CHECK(ring_buf_pop(&rb, &b) && b == 0xBB, "pop -> 0xBB");
    CHECK(ring_buf_pop(&rb, &b) && b == 0xCC, "pop -> 0xCC");
    CHECK(ring_buf_is_empty(&rb), "empty after drain");

    /* --- 3. 写满 + 溢出拒绝 --- */
    ESP_LOGI(TAG, "[3] full & overflow");
    for (int i = 0; i < BUF_SIZE - 1; i++)
        ring_buf_push(&rb, (uint8_t)(0x10 + i));
    CHECK(ring_buf_is_full(&rb), "full after capacity pushes");
    CHECK(ring_buf_count(&rb) == BUF_SIZE - 1, "count == capacity");
    CHECK(!ring_buf_push(&rb, 0xFF), "push on full returns false");
    CHECK(ring_buf_pop(&rb, &b) && b == 0x10, "first byte still 0x10 (not overwritten)");

    /* --- 4. 回绕 --- */
    ESP_LOGI(TAG, "[4] wrap-around");
    /* 清空剩余 */
    while (ring_buf_pop(&rb, &b)) {}
    /* 此时 head/tail 不在 0，连续 push/pop 会绕过数组末尾 */
    for (int round = 0; round < 3; round++) {
        for (int i = 0; i < 5; i++)
            ring_buf_push(&rb, (uint8_t)(0x20 + i));
        for (int i = 0; i < 5; i++) {
            bool ok = ring_buf_pop(&rb, &b);
            CHECK(ok && b == (uint8_t)(0x20 + i), "wrap round data intact");
        }
    }
    CHECK(ring_buf_is_empty(&rb), "empty after wrap test");

    /* --- 5. 交替 push/pop（模拟串口收发） --- */
    ESP_LOGI(TAG, "[5] interleaved push/pop");
    ring_buf_push(&rb, 1);
    ring_buf_push(&rb, 2);
    ring_buf_pop(&rb, &b);   /* 取走 1 */
    ring_buf_push(&rb, 3);
    ring_buf_push(&rb, 4);
    CHECK(ring_buf_count(&rb) == 3, "count == 3 after interleave");
    CHECK(ring_buf_pop(&rb, &b) && b == 2, "interleave pop -> 2");
    CHECK(ring_buf_pop(&rb, &b) && b == 3, "interleave pop -> 3");
    CHECK(ring_buf_pop(&rb, &b) && b == 4, "interleave pop -> 4");
    CHECK(ring_buf_is_empty(&rb), "empty after interleave");

    /* --- 汇总 --- */
    ESP_LOGI(TAG, "===== RESULT: %d PASS, %d FAIL =====", pass_count, fail_count);
    if (fail_count == 0)
        ESP_LOGI(TAG, "ALL PASS — ring buffer mechanics mastered!");
    else
        ESP_LOGE(TAG, "Fix push/pop and re-flash.");
}