#include "ring_buf.h"

/* ===== 以下由我提供（样板） ===== */

void ring_buf_init(ring_buf_t *rb, uint8_t *storage, size_t size)
{
    rb->buf = storage;
    rb->size = size;
    rb->head = 0;
    rb->tail = 0;
}

bool ring_buf_is_empty(const ring_buf_t *rb)
{
    return rb->head == rb->tail;
}

bool ring_buf_is_full(const ring_buf_t *rb)
{
    return (rb->head + 1) % rb->size == rb->tail;
}

size_t ring_buf_count(const ring_buf_t *rb)
{
    return (rb->head - rb->tail + rb->size) % rb->size;
}

/* ===== 以下两个函数由你手敲 ===== */

/*
 * push：写入一个字节
 *
 * 步骤提示（不是代码，自己想）：
 *   1. 算出 next = (head + 1) % size
 *   2. next == tail？→ 满了，返回 false（不覆盖旧数据！）
 *   3. buf[head] = byte
 *   4. head = next
 *   5. 返回 true
 *
 * 关键决策：满了是"拒绝写入"还是"覆盖最旧"？
 *   这里选拒绝——和 FreeRTOS ring buffer 一致。
 *   覆盖模式是另一种设计，以后可以加。
 */
bool ring_buf_push(ring_buf_t *rb, uint8_t byte)
{
    /* TODO: 你来实现（约 8 行） */
    if (ring_buf_is_full(rb))
    {
        return false;
    }
    (rb->head) = (rb->head + 1) % (rb->size);
    (rb->buf)[rb->head] = byte;
    return true;
}

/*
 * pop：读出一个字节
 *
 * 步骤提示：
 *   1. head == tail？→ 空了，返回 false
 *   2. *byte = buf[tail]
 *   3. tail = (tail + 1) % size
 *   4. 返回 true
 *
 * 注意：pop 不"擦除"数据，只是移动 tail。
 * 旧数据还在 buf 里，但逻辑上已不属于队列。
 */
bool ring_buf_pop(ring_buf_t *rb, uint8_t *byte)
{
    /* TODO: 你来实现（约 7 行） */
    if (ring_buf_is_empty(rb))
    {
        return false;
    }
    (rb->tail) = (rb->tail + 1) % (rb->size);
    *byte = (rb->buf)[rb->tail];
    return true;
}