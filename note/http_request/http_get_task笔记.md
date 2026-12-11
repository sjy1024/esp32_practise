# http_get_task 代码笔记

源码：`src/http_request/main/http_request_example_main.c`
核心类比：**socket ≈ 串口**，`write` ≈ 发送，`read` ≈ 接收，对端是网络服务器。

## 主流程（while(1) 循环）

```
① getaddrinfo  查地址：域名 → IP（DNS，TCP 只认 IP 不认域名）
② socket       拿句柄：向系统申请通信端点，此时还没联网
③ connect      拨号：TCP 三次握手在此发生，阻塞到成功/失败
④ write        发请求：把 GET 字符串发出去
⑤ setsockopt   设接收超时 5 秒（SO_RCVTIMEO），防 read 永久阻塞
⑥ read 循环    收响应：每次最多 63 字节，边收边 putchar 打印
⑦ close        挂断释放 → vTaskDelay 倒数 10 秒 → 回到 ①
```

## 陌生函数速查

| 函数 | 作用 | 备注 |
|---|---|---|
| `getaddrinfo(域名, 端口, &hints, &res)` | DNS 查询，结果挂链表 res | hints 是筛选条件：AF_INET=IPv4，SOCK_STREAM=TCP |
| `freeaddrinfo(res)` | 释放查询结果链表 | 内部 malloc 的，**成功/失败每条路径都要释放**，否则内存泄漏 |
| `inet_ntoa(addr)` | 32 位 IP → "x.x.x.x" 字符串 | network to ascii；非可重入（静态缓冲区），勿多任务同时调 |
| `socket()` | 申请 socket，返回 int 句柄 | 负数=失败；只占资源不连接 |
| `connect(s, 地址, 长度)` | 建立 TCP 连接 | 返回 0 成功 |
| `write(s, buf, len)` | 通过 socket 发送 | 网络版 HAL_UART_Transmit |
| `setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, ...)` | 设置 socket 选项 | 这里设接收超时，timeval = 秒 + 微秒 |
| `bzero(buf, n)` | 缓冲区清零 | 等价 memset(buf, 0, n) |
| `read(s, buf, n)` | 接收，返回实际字节数 | 见下方三态 |
| `close(s)` | 关闭 socket | 每条退出路径都要调 |

`(struct sockaddr_in *)res->ai_addr` 只是指针强转：通用地址 sockaddr → IPv4 专用 sockaddr_in，取 sin_addr。

## read 返回值三态（最重要）

| r | 含义 |
|---|---|
| `r > 0` | 收到 r 字节，继续读 |
| `r == 0` | **对方正常关闭连接**（不是错误！） |
| `r < 0` | 出错或超时，查 errno |

- **为什么循环读**：TCP 是字节流，没有消息边界；缓冲区 64B，响应上千字节，必须分多次收。和串口收数据要自己拼帧一个道理。
- **为什么能退出**：响应头 `Connection: close` → 服务器发完即关 → read 返回 0 → `while(r>0)` 退出。日志 `connection closed by server` 是正常结束。
- **改造后（2026-12-10）**：循环里 `r<0` 时立刻把 errno 存进局部变量再 `break`（后事打日志等调用都可能覆盖 errno）；`EAGAIN/EWOULDBLOCK` 打 WARN=超时，其他打 ERROR=真错误；循环外只有 `r==0` 才打"正常关闭"。

## HTTP 响应解析（2026-12-10 第二步）

- 响应结构：`状态行\r\n 头字段...\r\n \r\n 体`。分割点是**第一个空行**（`\r\n\r\n`），之后全是 body。
- 为什么用状态机：TCP 是字节流，`\r\n\r\n` 这 4 个字节可能被拆在两个 read 返回里；用"已连续匹配数 `crlf_match`"跨块续接，和串口拼帧状态机同理。
- 失配重置规则：失配后若当前字符是 `\r` 则记 1（可能是新分隔符的开头），否则归 0。
- 日志：`headers end, body starts here` 标记边界；收尾打状态行 + `total/header/body` 字节数。

## 请求报文结构（第 33–36 行 REQUEST）

```
GET / HTTP/1.0\r\n
Host: example.com:80\r\n
User-Agent: esp-idf/1.0 esp32\r\n
\r\n        ← 空行 = 请求头结束标记（协议规定）
```

HTTP/1.0 短连接：一次请求一条连接，用完就关。

## 其他要点

- `vTaskDelay(1000 / portTICK_PERIOD_MS)`：让出 CPU 1 秒（毫秒转 tick），不是死等。
- 失败重试模式：打日志 → 释放资源 → vTaskDelay → `continue` 回 while 开头。
- 思考题：服务器既不关连接也不发数据会怎样？→ 不会卡死，5 秒超时后 read 返回 -1（errno=EAGAIN），循环退出。