// holiday.c —— 请求 timor.tech 当日类型；网络/解析失败时按工作日兜底。
// 网络请求只在 holiday_refresh（后台任务）中执行；主循环只读缓存。
#include "holiday.h"
#include "http_get.h"

#include "esp_log.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>

static const char *TAG = "holiday";

static int   s_cache_yday = -1;
static bool  s_cache_workday = true;
static bool  s_ready = false;

bool holiday_is_workday(const struct tm *t)
{
    // 缓存尚未就绪，或跨天还没刷新：兜底周一至周五。
    if (!s_ready || t->tm_yday != s_cache_yday)
        return (t->tm_wday >= 1 && t->tm_wday <= 5);
    return s_cache_workday;
}

bool holiday_refresh(const struct tm *t)
{
    char date[40];
    snprintf(date, sizeof(date), "%04d-%02d-%02d",
             t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);

    char url[128];
    snprintf(url, sizeof(url), "https://timor.tech/api/holiday/info/%s", date);

    bool workday = true;
    bool ok = false;
    char *body = NULL;
    size_t len = 0;
    if (http_get(url, &body, &len, 8000)) {
        cJSON *root = cJSON_Parse(body);
        if (root) {
            cJSON *type = cJSON_GetObjectItem(root, "type");
            cJSON *tobj = type ? cJSON_GetObjectItem(type, "type") : NULL;
            cJSON *hol = cJSON_GetObjectItem(root, "holiday");
            int type_v = tobj ? tobj->valueint : 0;
            // type: 0=工作日 1=周末 2=节假日；holiday 非空=放假
            bool rest = (type_v == 1 || type_v == 2) || (hol && cJSON_IsObject(hol));
            workday = !rest;
            ok = true;
            ESP_LOGI(TAG, "%s workday=%d", date, !rest);
            cJSON_Delete(root);
        }
        free(body);
    }
    if (!ok) {
        // 接口不可达/解析失败：兜底周一至周五，并由上层缩短重试间隔。
        workday = (t->tm_wday >= 1 && t->tm_wday <= 5);
        ESP_LOGW(TAG, "holiday api unavailable, fallback weekday for %s", date);
    }

    s_cache_yday = t->tm_yday;
    s_cache_workday = workday;
    s_ready = true;
    return ok;
}
