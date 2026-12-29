// http_get.c —— 阻塞式 HTTPS GET（crt bundle 校验），正文累积到堆缓冲。
#include "http_get.h"
#include "esp_log.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "http";

static bool append_buf(char **buf, size_t *len, size_t *cap, const char *chunk, int rd)
{
    if (rd <= 0) return true;
    if (*len + (size_t)rd + 1 > *cap) {
        size_t ncap = *cap ? *cap * 2 : 1024;
        while (ncap < *len + (size_t)rd + 1) ncap *= 2;
        char *nb = (char *)realloc(*buf, ncap);
        if (!nb) return false;
        *buf = nb; *cap = ncap;
    }
    memcpy(*buf + *len, chunk, rd);
    *len += (size_t)rd;
    (*buf)[*len] = '\0';
    return true;
}

bool http_get(const char *url, char **out_body, size_t *out_len, int timeout_ms)
{
    *out_body = NULL; *out_len = 0;

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = timeout_ms,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .keep_alive_enable = false,
    };
    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (!cli) return false;
    // 浏览器 UA：timor.tech 等站点过 Cloudflare 需要
    esp_http_client_set_header(cli, "User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64)");
    // 中国天气网接口校验来源页，缺 Referer 会 403
    if (strstr(url, "weather.com.cn"))
        esp_http_client_set_header(cli, "Referer", "http://www.weather.com.cn/");

    char *buf = NULL;
    size_t len = 0, cap = 0;
    bool ok = false;

    if (esp_http_client_open(cli, 0) == ESP_OK && esp_http_client_fetch_headers(cli) >= 0) {
        int status = esp_http_client_get_status_code(cli);
        int rd = -1;
        char chunk[1024];
        if (status == 200) {
            while ((rd = esp_http_client_read(cli, chunk, sizeof(chunk))) > 0) {
                if (!append_buf(&buf, &len, &cap, chunk, rd)) break;
            }
            ok = (rd == 0 && len > 0 && esp_http_client_is_complete_data_received(cli));
        } else {
            ESP_LOGW(TAG, "http status=%d", status);
        }
    }
    esp_http_client_close(cli);
    esp_http_client_cleanup(cli);

    if (!ok) { free(buf); buf = NULL; len = 0; }
    *out_body = buf;
    *out_len = len;
    return ok;
}