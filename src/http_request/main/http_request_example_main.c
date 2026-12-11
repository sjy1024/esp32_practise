/* HTTP GET Example using plain POSIX sockets

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <string.h>
#include <stdlib.h> /* malloc/free */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "protocol_examples_common.h"

#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "lwip/netdb.h"
#include "lwip/dns.h"
#include "sdkconfig.h"
#include "ring_buf.h"
#include "cJSON.h"

/* Constants that aren't configurable in menuconfig */
#define WEB_SERVER "httpbin.org"
#define WEB_PORT "80"
#define WEB_PATH "/json"

static const char *TAG = "example";

static const char *REQUEST = "GET " WEB_PATH " HTTP/1.0\r\n"
                             "Host: " WEB_SERVER ":" WEB_PORT "\r\n"
                             "User-Agent: esp-idf/1.0 esp32\r\n"
                             "\r\n";

static void http_get_task(void *pvParameters)
{
    const struct addrinfo hints = {
        .ai_family = AF_INET,
        .ai_socktype = SOCK_STREAM,
    };
    struct addrinfo *res;
    struct in_addr *addr;
    int s, r;
    char recv_buf[64];

    while (1)
    {
        int err = getaddrinfo(WEB_SERVER, WEB_PORT, &hints, &res);

        if (err != 0 || res == NULL)
        {
            ESP_LOGE(TAG, "DNS lookup failed err=%d res=%p", err, res);
            vTaskDelay(1000 / portTICK_PERIOD_MS);
            continue;
        }

        /* Code to print the resolved IP.

           Note: inet_ntoa is non-reentrant, look at ipaddr_ntoa_r for "real" code */
        addr = &((struct sockaddr_in *)res->ai_addr)->sin_addr; // 强转为IPV4专用的地址
        ESP_LOGI(TAG, "DNS lookup succeeded. IP=%s", inet_ntoa(*addr));

        s = socket(res->ai_family, res->ai_socktype, 0);
        if (s < 0)
        {
            ESP_LOGE(TAG, "... Failed to allocate socket.");
            freeaddrinfo(res);
            vTaskDelay(1000 / portTICK_PERIOD_MS);
            continue;
        }
        ESP_LOGI(TAG, "... allocated socket");

        if (connect(s, res->ai_addr, res->ai_addrlen) != 0)
        {
            ESP_LOGE(TAG, "... socket connect failed errno=%d", errno);
            close(s);
            freeaddrinfo(res);
            vTaskDelay(4000 / portTICK_PERIOD_MS);
            continue;
        }

        ESP_LOGI(TAG, "... connected");
        freeaddrinfo(res);

        if (write(s, REQUEST, strlen(REQUEST)) < 0)
        {
            ESP_LOGE(TAG, "... socket send failed");
            close(s);
            vTaskDelay(4000 / portTICK_PERIOD_MS);
            continue;
        }
        ESP_LOGI(TAG, "... socket send success");

        struct timeval receiving_timeout;
        receiving_timeout.tv_sec = 5;
        receiving_timeout.tv_usec = 0;
        if (setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &receiving_timeout,
                       sizeof(receiving_timeout)) < 0)
        {
            ESP_LOGE(TAG, "... failed to set socket receiving timeout");
            close(s);
            vTaskDelay(4000 / portTICK_PERIOD_MS);
            continue;
        }
        ESP_LOGI(TAG, "... set socket receiving timeout success");

        /* Read HTTP response */
        bool status_done = false;  /* 状态行是否已收完 */
        bool body_started = false; /* 是否已越过 \r\n\r\n 空行 */
        int crlf_match = 0;        /* "\r\n\r\n" 已连续匹配到的字符数 */
        int total_bytes = 0, header_bytes = 0, body_bytes = 0;
        char status_line[64] = {0};
        int status_len = 0;
        static const char kHeaderEnd[] = "\r\n\r\n";

        /* 循环队列：累积 body 字节，read 结束后再线性化给 cJSON */
        uint8_t body_storage[2048];
        ring_buf_t rb;
        ring_buf_init(&rb, body_storage, sizeof(body_storage));

        do
        {
            bzero(recv_buf, sizeof(recv_buf));
            r = read(s, recv_buf, sizeof(recv_buf) - 1);
            if (r < 0)
            {
                int read_errno = errno; /* errno 要立刻存下来：后续任何函数调用（包括打日志）都可能覆盖它 */
                if (read_errno == EAGAIN || read_errno == EWOULDBLOCK)
                {
                    ESP_LOGW(TAG, "... read timeout: no data for 5s (SO_RCVTIMEO fired), connection still open. errno=%d", read_errno);
                }
                else
                {
                    ESP_LOGE(TAG, "... read error errno=%d", read_errno);
                }
                break;
            }
            for (int i = 0; i < r; i++)
            {
                char c = recv_buf[i];
                total_bytes++;

                if (!body_started)
                {
                    /* 状态行：第一行（"HTTP/1.1 200 OK"），到 \n 为止 */
                    if (!status_done)
                    {
                        if (c == '\n')
                        {
                            status_done = true;
                            if (status_len > 0 && status_line[status_len - 1] == '\r')
                            {
                                status_line[--status_len] = '\0';
                            }
                        }
                        else if (status_len < sizeof(status_line) - 1)
                        {
                            status_line[status_len++] = c;
                        }
                    }

                    /* DFA：跨 read 块匹配头/体分隔符 \r\n\r\n */
                    if (c == kHeaderEnd[crlf_match])
                    {
                        if (++crlf_match == 4)
                        {
                            body_started = true;
                            header_bytes = total_bytes; /* 含结尾空行 4 字节 */
                            crlf_match = 0;
                            ESP_LOGI(TAG, "\n---------- headers end, body starts here ----------");
                        }
                    }
                    else
                    {
                        crlf_match = (c == '\r') ? 1 : 0;
                    }
                }
                else
                {
                    body_bytes++;
                    if (!ring_buf_push(&rb, (uint8_t)c))
                    {
                        ESP_LOGW(TAG, "body ring_buf full, byte dropped");
                    }
                }
                putchar(c);
            }
        } while (r > 0);

        if (r == 0)
        {
            ESP_LOGI(TAG, "... connection closed by server, response finished normally (read returns 0).");
        }
        ESP_LOGI(TAG, "status line: \"%s\"", status_line);
        ESP_LOGI(TAG, "total=%d bytes, header=%d, body=%d", total_bytes, header_bytes, body_bytes);

        /* ===== 循环队列 → 线性化 → cJSON 解析 ===== */
        size_t body_len = ring_buf_count(&rb);
        if (body_len > 0)
        {
            uint8_t *body_str = malloc(body_len + 1);
            if (body_str)
            {
                for (size_t i = 0; i < body_len; i++)
                    ring_buf_pop(&rb, &body_str[i]);
                body_str[body_len] = '\0';

                cJSON *json = cJSON_Parse((char *)body_str);
                if (json)
                {
                    /* httpbin.org/json 返回 {"slideshow":{"title":...,"author":...,...}} */
                    cJSON *slideshow = cJSON_GetObjectItem(json, "slideshow");
                    if (slideshow)
                    {
                        cJSON *title  = cJSON_GetObjectItem(slideshow, "title");
                        cJSON *author = cJSON_GetObjectItem(slideshow, "author");
                        if (cJSON_IsString(title))
                            ESP_LOGI(TAG, "JSON title:  %s", title->valuestring);
                        if (cJSON_IsString(author))
                            ESP_LOGI(TAG, "JSON author: %s", author->valuestring);
                    }
                    cJSON_Delete(json); /* 解析树内部 malloc 的，必须释放 */
                }
                else
                {
                    ESP_LOGW(TAG, "cJSON_Parse failed — body is not JSON");
                }
                free(body_str);
            }
        }
        close(s);
        for (int countdown = 10; countdown >= 0; countdown--)
        {
            ESP_LOGI(TAG, "%d... ", countdown);
            vTaskDelay(1000 / portTICK_PERIOD_MS);
        }
        ESP_LOGI(TAG, "Starting again!");
    }
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* This helper function configures Wi-Fi or Ethernet, as selected in menuconfig.
     * Read "Establishing Wi-Fi or Ethernet Connection" section in
     * examples/protocols/README.md for more information about this function.
     */
    ESP_ERROR_CHECK(example_connect());

    xTaskCreate(&http_get_task, "http_get_task", 8192, NULL, 5, NULL);
}
