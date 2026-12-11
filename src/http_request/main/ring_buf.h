#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/*
 * 循环队列（环形缓冲区）—— "浪费一格" 方案
 *
 * 可用容量 = size - 1（牺牲一个格子区分满/空）
 *   空：head == tail
 *   满：(head + 1) % size == tail
 *
 * STM32 类比：DMA 写指针 = head，软件读指针 = tail。
 * 单生产者 + 单消费者时不需要锁（和 DMA+主循环 一个道理）。
 */
typedef struct {
    uint8_t *buf;   /* 外部提供的存储数组 */
    size_t size;    /* 数组总长度 */
    size_t head;    /* 下一个写入位置 */
    size_t tail;    /* 下一个读出位置 */
} ring_buf_t;

void   ring_buf_init(ring_buf_t *rb, uint8_t *storage, size_t size);
bool   ring_buf_push(ring_buf_t *rb, uint8_t byte);   /* 满→false，不覆盖 */
bool   ring_buf_pop(ring_buf_t *rb, uint8_t *byte);    /* 空→false */
bool   ring_buf_is_empty(const ring_buf_t *rb);
bool   ring_buf_is_full(const ring_buf_t *rb);
size_t ring_buf_count(const ring_buf_t *rb);