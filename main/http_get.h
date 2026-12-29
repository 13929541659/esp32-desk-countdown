// http_get.h —— 阻塞式 HTTPS GET，返回堆分配的响应体（调用方 free）
#pragma once
#include <stddef.h>
#include <stdbool.h>

// 成功返回 true，*out_body 指向堆分配的以 '\0' 结尾缓冲（*out_len 为正文长度）。
// 失败返回 false，*out_body 置 NULL。
bool http_get(const char *url, char **out_body, size_t *out_len, int timeout_ms);