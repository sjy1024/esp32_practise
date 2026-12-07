#pragma once
#include <stdbool.h>

void led_init(void);
void led_set(bool on);
bool led_get_state(void); // ★ 新增，Step 5 的 status 命令要靠它