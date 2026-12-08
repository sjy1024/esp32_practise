# 消息队列怎么理解：结合串口控灯项目

本文对应项目：[main.c](../src/serial_led_demo/main/main.c)。

先记住一句话：**串口任务把命令放进队列，LED 任务从队列取命令；没有命令时，LED 任务可以睡着等，命令到来或等待超时后再继续执行。**

## 1. 把队列想成两个任务之间的收件箱

本项目有两个任务：

- `cmd_task`：接收串口字符，拼成一行，再调用 `process_command()` 解析命令。
- `led_task`：接收解析好的命令，管理 LED 的模式、翻转时间和亮灭输出。

中间的消息队列就像一个收件箱：

```text
用户输入 blink 500
        ↓
cmd_task 收到一行文字
        ↓
process_command() 解析成 LED_Command
        ↓
xQueueSend() 把命令放进队列
        ↓
[ 消息队列：保存尚未被取走的命令 ]
        ↓
xQueueReceive() 取出一条命令
        ↓
led_task 根据命令控制灯
```

队列里装的是“请灯做什么”的命令。真正操作 LED 的代码在 `led_task` 中执行。

## 2. 队列里放的是什么？

项目里的消息类型：

```c
typedef struct
{
    LED_CommandType type;
    int blink_interval_ms;
} LED_Command;
```

例如输入 `blink 500`，解析后相当于得到：

```c
LED_Command command = {
    .type = CMD_BLINK,
    .blink_interval_ms = 500,
};
```

输入 `led off`，消息的 `type` 就是 `CMD_LED_OFF`。LED 任务根据 `type` 决定执行哪个分支。

这里发送的是结构化的命令，不需要 LED 任务再去解析字符串。

## 3. 创建队列：准备一个能存 8 条命令的收件箱

`app_main()` 中：

```c
s_led_queue = xQueueCreate(8, sizeof(LED_Command));
```

| 内容 | 含义 |
|---|---|
| `8` | 最多保存 8 条尚未被取走的命令 |
| `sizeof(LED_Command)` | 每条消息占一个 `LED_Command` 结构体的大小 |
| `s_led_queue` | 队列的句柄，发送和接收时用它指定同一个队列 |

本项目使用普通的队尾发送、队头接收，命令按进入队列的先后顺序被取出。

“发送成功”表示命令已交给队列；它不等于“LED 已经执行完命令”。

## 4. 发送命令：xQueueSend()

`process_command()` 解析完成后：

```c
if (xQueueSend(s_led_queue, &command, pdMS_TO_TICKS(100)) != pdPASS)
{
    ESP_LOGW(TAG, "命令队列已满，请重试");
}
```

可以读成：

> 把 command 这条命令放进队列。如果队列满了，最多等约 100ms，看是否腾出位置。如果最后仍然没能放进去，就打印警告。

| 参数 | 通俗理解 |
|---|---|
| `s_led_queue` | 往哪个收件箱投递 |
| `&command` | 从哪里读取要投递的消息 |
| `pdMS_TO_TICKS(100)` | 队列满时，最多等待多少个 tick |

队列有空位时，直接发送，不需要等满 100ms。

**这里队列会复制整个 `LED_Command` 的内容。** `&command` 是告诉队列“从这个地址复制消息”，并不是把这个局部变量的地址作为消息存起来。因此，发送成功后，`process_command()` 可以返回，队列中仍然保存着自己的消息副本。

## 5. 最关键的一句：xQueueReceive() 到底怎么执行？

`led_task()` 中：

```c
if (xQueueReceive(s_led_queue, &command, wait_ticks) == pdPASS)
{
    switch (command.type)
    {
        // 按命令类型执行操作
    }
}
```

容易误解的地方在于：平时看到 `if`，会以为它马上就判断完了。但这里需要先调用 `xQueueReceive()`，它可能等待一段时间，返回以后才能比较结果。

把它拆成两句，意思不变：

```c
// 第一步：尝试取命令。可能立即结束，也可能先等待。
BaseType_t result = xQueueReceive(s_led_queue, &command, wait_ticks);

// 第二步：函数返回后，再判断有没有成功取到命令。
if (result == pdPASS)
{
    // 成功取到命令，才使用 command 处理业务。
}

// 收到命令或等待超时，都会继续走到这里。
```

这句可以直接翻译成：

> 去队列里取一条命令。没有就等，最多等 wait_ticks。成功取到了，就进入 if 的大括号；没有取到，就跳过大括号，继续往下执行。

### 三个参数和返回结果

| 内容 | 含义 |
|---|---|
| `s_led_queue` | 从哪个队列取命令 |
| `&command` | 成功取到后，把消息复制到本任务的 `command` 变量中 |
| `wait_ticks` | 队列为空时，最多等多久，单位是 tick |
| 返回 `pdPASS` | 成功取到一条消息，同时这条消息被移出队列 |
| 超时返回 `errQUEUE_EMPTY` | 没有取到消息，不能把 `command` 当作一条新命令来处理 |

发送端和接收端都用了变量名 `command`，但它们是两个不同的局部变量，靠队列复制消息来传递数据。

### 情况一：队列里已经有命令

```text
调用 xQueueReceive()
        ↓
发现队列里已有 led off
        ↓
立即取出，复制到 command
        ↓
返回 pdPASS
        ↓
进入 if，处理 led off
```

即使 `wait_ticks` 对应 500ms，也不需要等满 500ms。

### 情况二：队列为空，等待中来了命令

```text
调用 xQueueReceive()，最多等 500ms
        ↓
队列为空，LED 任务进入阻塞状态
        ↓
约 200ms 后，串口任务发送了 led off
        ↓
LED 任务解除阻塞，获得调度后取出命令
        ↓
xQueueReceive() 返回 pdPASS
        ↓
进入 if，处理 led off
```

这里的 500ms 是最长等待时间。消息到来会提前结束等待，不必继续等满 500ms。

### 情况三：等到超时，还是没有命令

```text
调用 xQueueReceive()，最多等 500ms
        ↓
队列为空，LED 任务进入阻塞状态
        ↓
等待超时，仍然没有消息
        ↓
任务恢复运行，xQueueReceive() 返回 errQUEUE_EMPTY
        ↓
if 条件不成立，跳过命令处理
        ↓
继续执行后面的翻转时间检查
```

**超时不会让任务退出，也不会自动跳回 while 开头。程序会继续执行 if 后面的代码。**

## 6. “任务等待”时，CPU 在做什么？

可以把阻塞理解成：

> LED 任务告诉 FreeRTOS：“我现在没有事做。有命令或时间到了，再让我继续。”

在此期间：

- LED 任务停在 `xQueueReceive()` 这个调用中，暂时不执行后面的代码。
- 它不占着 CPU 反复检查队列，其他就绪任务可以运行；没有可运行的业务任务时可以运行空闲任务。
- 消息到来或等待超时后，它解除阻塞，获得 CPU 后从这里继续。

这是同一次函数调用的等待和返回，不需要自己再写一个循环去反复收命令。

## 7. 本项目怎么用队列等待来实现闪烁间隔？

闪烁函数本身只翻转一次：

```c
static void led_blink_step(LED *led)
{
    led_set(!led_get_state());
    led->last_toggle_tick = xTaskGetTickCount();
}
```

它不负责延时。延时由任务中的队列等待配合时间检查实现。

先算距离下次翻转还差多久：

```c
TickType_t wait_ticks = portMAX_DELAY;
if (led->state == LED_BLINK)
{
    TickType_t interval = pdMS_TO_TICKS(led->blink_interval_ms);
    TickType_t elapsed = xTaskGetTickCount() - led->last_toggle_tick;
    wait_ticks = elapsed < interval ? interval - elapsed : 0;
}
```

用毫秒理解就是：

```text
应该间隔 500ms
已经过去 200ms
还需等待 300ms
```

再用剩余时间等命令：

```c
if (xQueueReceive(s_led_queue, &command, wait_ticks) == pdPASS)
{
    // 收到了命令，就处理命令。
}
```

最后，无论这次是否收到命令，都检查翻转时间：

```c
if (led->state == LED_BLINK &&
    (TickType_t)(xTaskGetTickCount() - led->last_toggle_tick) >=
        pdMS_TO_TICKS(led->blink_interval_ms))
{
    ledstate_scan(led);
}
```

**队列超时负责让任务恢复运行，底部的时间检查负责决定是否翻转灯。**

`ledstate_scan()` 在 `LED_BLINK` 模式下会调用 `led_blink_step()`，翻转一次并记录新时刻。下一轮循环再据此计算等待时间。

### 不同等待值的意思

| `wait_ticks` | 队列为空时会怎样 |
|---|---|
| `0` | 不等待，立即返回没有消息，继续往下检查翻转时间 |
| 一个有限值 | 最多等待这么多个 tick，收到消息可提前结束 |
| `portMAX_DELAY` | 本项目在常亮、常灭时用它表示一直等命令；通常启用任务挂起支持时可无限等待 |

常亮、常灭时，没有定时翻转的需求，灯会维持输出，因此任务可以一直等下一条命令。

### tick 和毫秒的关系

当前项目 `sdkconfig` 中配置为：

```text
CONFIG_FREERTOS_HZ=100
```

也就是每秒 100 个 tick，一个 tick 对应 10ms：

```c
pdMS_TO_TICKS(500)  // 50 tick
pdMS_TO_TICKS(100)  // 10 tick
```

`xTaskGetTickCount()`、`wait_ticks` 和 `last_toggle_tick` 都使用 tick 单位。上面的毫秒时间线是便于理解的近似描述，实际动作还受 tick 精度和任务调度影响。

## 8. 完整走一遍：blink 500 中途收到 status

假设没有其他命令，时间线如下：

| 大约时刻 | 发生什么 | LED 任务怎么做 |
|---|---|---|
| 0ms | 收到 `blink 500` | 改成闪烁模式，先置灭再扫描翻转为亮，记录时刻 |
| 0ms | 开始下一轮循环 | 算出剩余约 500ms，调用 `xQueueReceive()` 等待 |
| 200ms | 收到 `status` | 提前结束等待，返回 `pdPASS`，进入 if 打印状态 |
| 200ms | 执行底部时间检查 | 还没到 500ms，不翻转 |
| 200ms | 开始下一轮循环 | 已过约 200ms，只再等约 300ms |
| 500ms | 没有新命令，等待超时 | 跳过命令处理，底部检查到期，翻转为灭 |
| 500ms 后 | 继续循环 | 从新翻转时刻算起，再等约 500ms |

`status` 不修改 `last_toggle_tick`，所以不会重新开始一个 500ms 的计时。

如果在约 200ms 收到的是 `led off`，任务会提前醒来，改为 `LED_OFF` 并灭灯。底部检查发现已经不是闪烁模式，就不会再翻转。

底部检查放在命令处理之后，还有一个作用：即使队列里连续有命令，也会在每轮处理完一条后检查是否到期，不必等队列接收超时才检查。

## 9. 和 STM32 裸机写法对照

在 STM32 裸机中，你可能会在主循环里同时检查命令和时间：

```c
while (1)
{
    检查是否收到命令();
    检查是否到达翻转时间();
}
```

本项目的任务也在组织这两件事，只是可以在没有事情时阻塞等待：

```c
while (1)
{
    计算距离下次翻转还差多久();

    if (在规定时间内收到命令())
    {
        处理命令();
    }

    检查是否到达翻转时间();
}
```

如果直接在翻转后调用 `vTaskDelay(500ms对应的tick数)`，这段延时通常不会因为队列里来了命令而提前结束。用 `xQueueReceive()` 等待，就能同时满足：

- 没有命令：到时间后恢复运行，检查是否翻转。
- 有命令：提前恢复运行，处理开灯、关灯或状态查询。

## 10. 为什么要让两个任务通过队列协作？

项目采取的是“串口任务发请求，LED 任务统一执行”的方式。

命令可以先在队列中排队；LED 任务按顺序处理。运行期间，`led_0` 的模式、计时信息和 LED 输出都由这个任务统一管理，避免两个任务同时改这些数据。启动时的 `led_init()` 则由 `app_main()` 完成。

队列解决了命令的传递和等待；状态机负责表达当前模式及相应动作；任务负责持续组织接收、处理和计时检查。

## 11. 预测后再验证

1. 队列里已经有命令，`wait_ticks` 对应 500ms，还会等满 500ms 吗？
2. 队列为空，等了约 200ms 后来了 `led off`，会不会立刻满足接收条件？
3. 等待超时后，程序会进入处理命令的 `switch` 吗？
4. 等待超时后，还会执行底部的翻转时间检查吗？
5. 执行 `blink 500` 后，中途发 `status`，下一轮为什么只等剩余时间？

参考答案：

1. 不会，有消息就直接取。
2. 会，LED 任务解除阻塞，获得调度后处理命令。
3. 不会，没有取到新命令就跳过 if 大括号。
4. 会，if 后面的代码照常执行。
5. 因为 `status` 没有改上次翻转时刻，剩余时间仍按原来的时刻计算。
