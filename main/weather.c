// weather.c —— 请求中国天气网（中国气象局官方数据）南沙区实况+逐日预报，解析今日/次日天气。
// 接口返回 JS 片段：var dataSK = {...实况...}; var fc = {"f":[...逐日...]};
// 实况取 dataSK（temp/weather/weathercode），次日取 fc.f[1]（fa 白天天气码 / fc 最高 / fd 最低）。
#include "weather.h"
#include "http_get.h"
#include "config.h"

#include "esp_log.h"
#include "cJSON.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static const char *TAG = "weather";

#define WX_INDEX_URL "http://d1.weather.com.cn/weather_index/101280112.html"
#define WX_CITY_NAME "广州南沙"

// 中国天气网天气码（00 晴 01 多云 02 阴 03 阵雨 ... 53 霾）→ 内部简化码（沿用原 WMO 风格，
// 保证 UI 文案、图标和离线语音片段无需扩充字库即可匹配）
static int cn_code_to_internal(const char *s)
{
    if (!s) return -1;
    size_t l = strlen(s);
    if (l < 2) return -1;
    char a = s[l - 2], b = s[l - 1];
    if (a < '0' || a > '9' || b < '0' || b > '9') return -1;
    int n = (a - '0') * 10 + (b - '0');
    switch (n) {
    case 0:  return 0;    // 晴
    case 1:  return 2;    // 多云
    case 2:  return 3;    // 阴
    case 3:  return 80;   // 阵雨
    case 4: case 5: return 95;   // 雷阵雨 / 雷阵雨伴冰雹
    case 6:  return 77;   // 雨夹雪
    case 7:  return 61;   // 小雨
    case 8:  return 63;   // 中雨
    case 9: case 10: case 11: case 12: return 65;  // 大雨~特大暴雨
    case 13: case 14: case 15: case 16: case 17: return 73; // 阵雪~暴雪
    case 18: return 45;   // 雾
    case 19: return 56;   // 冻雨
    case 20: case 29: case 30: case 31: case 32: return 45; // 沙尘（字库内近似显示“雾”）
    case 21: return 63;   // 小到中雨
    case 22: case 23: case 24: case 25: return 65;  // 中到大雨~大暴雨到特大暴雨
    case 26: case 27: case 28: return 73; // 小到中雪~大到暴雪
    case 53: return 45;   // 霾（近似显示“雾”）
    default: return -1;
    }
}

// 天气码缺失时按中文天气现象兜底
static int cn_text_to_internal(const char *t)
{
    if (!t || !t[0]) return 0;
    if (strstr(t, "雷")) return 95;
    if (strstr(t, "雪")) return 73;
    if (strstr(t, "冻雨")) return 56;
    if (strstr(t, "雾") || strstr(t, "霾") || strstr(t, "沙") || strstr(t, "尘")) return 45;
    if (strstr(t, "特大暴雨") || strstr(t, "大暴雨") || strstr(t, "暴雨") ||
        strstr(t, "大雨") || strstr(t, "中雨")) return 65;
    if (strstr(t, "阵雨")) return 80;
    if (strstr(t, "雨")) return 61;
    if (strstr(t, "多云")) return 2;
    if (strstr(t, "阴")) return 3;
    if (strstr(t, "晴")) return 0;
    return 0;
}

// 从 JS 文本中截取 key 后的第一个完整 JSON 对象（按花括号配平，跳过字符串内容）
static char *extract_js_object(const char *body, const char *key)
{
    const char *p = body ? strstr(body, key) : NULL;
    if (!p) return NULL;
    p = strchr(p, '{');
    if (!p) return NULL;
    int depth = 0;
    bool in_str = false, esc = false;
    const char *q = p;
    for (; *q; q++) {
        char ch = *q;
        if (in_str) {
            if (esc) esc = false;
            else if (ch == '\\') esc = true;
            else if (ch == '"') in_str = false;
            continue;
        }
        if (ch == '"') in_str = true;
        else if (ch == '{') depth++;
        else if (ch == '}') {
            depth--;
            if (depth == 0) { q++; break; }
        }
    }
    if (depth != 0) return NULL;
    size_t n = (size_t)(q - p);
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    memcpy(out, p, n);
    out[n] = '\0';
    return out;
}

static void get_str(const cJSON *o, const char *k, char *dst, size_t cap)
{
    if (!dst || cap == 0) return;
    dst[0] = '\0';
    const cJSON *it = cJSON_GetObjectItem(o, k);
    if (it && cJSON_IsString(it) && it->valuestring)
        snprintf(dst, cap, "%s", it->valuestring);
}

void weather_fetch(weather_t *w)
{
    w->valid = false;

    char *body = NULL;
    size_t len = 0;
    if (!http_get(WX_INDEX_URL, &body, &len, 8000)) {
        ESP_LOGW(TAG, "fetch failed");
        return;
    }

    char *sk_js = extract_js_object(body, "var dataSK");
    char *fc_js = extract_js_object(body, "var fc");
    cJSON *sk = sk_js ? cJSON_Parse(sk_js) : NULL;
    cJSON *fc = fc_js ? cJSON_Parse(fc_js) : NULL;
    bool ok = false;

    if (sk && fc) {
        char temp[16], cond[32], wcode[16];
        get_str(sk, "temp", temp, sizeof(temp));
        get_str(sk, "weather", cond, sizeof(cond));
        get_str(sk, "weathercode", wcode, sizeof(wcode));

        cJSON *farr = cJSON_GetObjectItem(fc, "f");
        cJSON *tom = (farr && cJSON_IsArray(farr) && cJSON_GetArraySize(farr) >= 2)
                     ? cJSON_GetArrayItem(farr, 1) : NULL;
        if (temp[0] && tom) {
            char fa[8], fmax[16], fmin[16];
            get_str(tom, "fa", fa, sizeof(fa));
            get_str(tom, "fc", fmax, sizeof(fmax));
            get_str(tom, "fd", fmin, sizeof(fmin));
            if (fmax[0] && fmin[0]) {
                w->temp_now = (float)atof(temp);
                int c = cn_code_to_internal(wcode);
                if (c < 0) c = cn_text_to_internal(cond);
                w->code_now = c;

                w->tmax_tom = (float)atof(fmax);
                w->tmin_tom = (float)atof(fmin);
                int ct = cn_code_to_internal(fa);
                if (ct < 0) ct = cn_text_to_internal(cond);
                w->code_tom = ct;
                ok = true;
            }
        }
    }

    if (sk) cJSON_Delete(sk);
    if (fc) cJSON_Delete(fc);
    free(sk_js);
    free(fc_js);
    free(body);

    if (!ok) {
        ESP_LOGW(TAG, "parse failed");
        return;
    }
    w->valid = true;
    ESP_LOGI(TAG, "src=cma city=%s now=%.1fC cond=%s code=%d | tom max=%.1f min=%.1f code=%d",
             WX_CITY_NAME, w->temp_now, weather_condition_text(w->code_now), w->code_now,
             w->tmax_tom, w->tmin_tom, w->code_tom);
}

// 内部简化码 → 短中文（字库子集内用字）
const char *weather_condition_text(int code)
{
    if (code == 0) return "晴";
    if (code == 1) return "晴";
    if (code == 2) return "多云";
    if (code == 3) return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code == 51 || code == 53 || code == 55) return "毛毛雨";
    if (code == 56 || code == 57) return "冻雨";
    if (code == 61) return "小雨";
    if (code == 63) return "中雨";
    if (code == 65) return "大雨";
    if (code == 66 || code == 67) return "冻雨";
    if (code == 71 || code == 73 || code == 75) return "雪";
    if (code == 77) return "雪";
    if (code == 80) return "阵雨";
    if (code == 81) return "阵雨";
    if (code == 82) return "大雨";
    if (code == 85 || code == 86) return "雪";
    if (code >= 95) return "雷暴";
    return "未知";
}