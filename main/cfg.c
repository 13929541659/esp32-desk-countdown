// cfg.c —— 用户配置持久化 + 法定退休日计算
#include "cfg.h"

#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "cfg";

#define CFG_NS   "user"
#define CFG_KEY  "cfg"

const char *CFG_TITLE_CN[TITLE_COUNT] = {
    "先生", "女士", "大爷", "阿婆", "小姐", "小哥",
};

static app_cfg_t s_cfg;
static char       s_name[24];

static void set_defaults(app_cfg_t *c)
{
    memset(c, 0, sizeof(*c));
    c->magic = CFG_MAGIC;
    strcpy(c->surname, "谢");
    c->title    = TITLE_XIANSHENG;
    c->sex      = 0;
    c->fem_role = 0;
    c->by = 1986; c->bm = 1; c->bd = 2;
    c->w[0][0] = 8;  c->w[0][1] = 30;   // 上班
    c->w[1][0] = 12; c->w[1][1] = 30;   // 午休开始
    c->w[2][0] = 13; c->w[2][1] = 30;   // 午休结束
    c->w[3][0] = 17; c->w[3][1] = 30;   // 下班
    strcpy(c->ssid, "206");
    strcpy(c->pass, "12345678");
}

int cfg_validate(const app_cfg_t *c)
{
    if (c->title >= TITLE_COUNT) return -1;
    if (c->by < 1940 || c->by > 2020) return -2;
    if (c->bm < 1 || c->bm > 12) return -3;
    if (c->bd < 1 || c->bd > 31) return -4;
    int t[4];
    for (int i = 0; i < 4; i++) {
        if (c->w[i][0] > 23 || c->w[i][1] > 59) return -5;
        t[i] = c->w[i][0] * 60 + c->w[i][1];
    }
    // 必须严格递增：上班 < 午休开始 < 午休结束 < 下班
    if (!(t[0] < t[1] && t[1] <= t[2] && t[2] < t[3])) return -6;
    return 0;
}

void cfg_init(void)
{
    set_defaults(&s_cfg);

    nvs_handle_t h;
    if (nvs_open(CFG_NS, NVS_READONLY, &h) == ESP_OK) {
        app_cfg_t tmp;
        size_t len = sizeof(tmp);
        if (nvs_get_blob(h, CFG_KEY, &tmp, &len) == ESP_OK && len == sizeof(tmp) &&
            tmp.magic == CFG_MAGIC && cfg_validate(&tmp) == 0) {
            s_cfg = tmp;
        } else {
            ESP_LOGW(TAG, "no valid cfg in NVS, use defaults");
        }
        nvs_close(h);
    }
    s_name[0] = 0;
    cfg_name();
    ESP_LOGI(TAG, "cfg: %s sex=%d role=%d birth=%04d-%02d-%02d work=%02d:%02d-%02d:%02d/%02d:%02d-%02d:%02d ssid=%s",
             s_name, s_cfg.sex, s_cfg.fem_role, s_cfg.by, s_cfg.bm, s_cfg.bd,
             s_cfg.w[0][0], s_cfg.w[0][1], s_cfg.w[1][0], s_cfg.w[1][1],
             s_cfg.w[2][0], s_cfg.w[2][1], s_cfg.w[3][0], s_cfg.w[3][1], s_cfg.ssid);
}

app_cfg_t *cfg_get(void) { return &s_cfg; }

bool cfg_save(void)
{
    if (cfg_validate(&s_cfg) != 0) {
        ESP_LOGE(TAG, "save rejected: invalid cfg");
        return false;
    }
    s_cfg.magic = CFG_MAGIC;
    nvs_handle_t h;
    if (nvs_open(CFG_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    esp_err_t e = nvs_set_blob(h, CFG_KEY, &s_cfg, sizeof(s_cfg));
    if (e == ESP_OK) e = nvs_commit(h);
    nvs_close(h);
    if (e == ESP_OK) {
        s_name[0] = 0;
        cfg_name();
        ESP_LOGI(TAG, "cfg saved: %s", s_name);
    }
    return e == ESP_OK;
}

void cfg_reset(void)
{
    set_defaults(&s_cfg);
    cfg_save();
}

const char *cfg_name(void)
{
    if (s_name[0]) return s_name;
    const char *t = (s_cfg.title < TITLE_COUNT) ? CFG_TITLE_CN[s_cfg.title] : "先生";
    snprintf(s_name, sizeof(s_name), "%s%s", s_cfg.surname, t);
    return s_name;
}

int cfg_wsec(int idx)
{
    if (idx < 0 || idx > 3) return 0;
    return s_cfg.w[idx][0] * 3600 + s_cfg.w[idx][1] * 60;
}

static int days_in_month(int y, int m)
{
    static const int dm[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

// 中国法定退休：男 60、女干部/管理 55、女工人 50；2025-01-01 起渐进延迟
//   男、女干部：自 1965-01 / 1970-01 出生起，每 4 个月出生延 1 个月，封顶 36（→63 / 58 岁）
//   女工人：自 1975-01 出生起，每 2 个月出生延 1 个月，封顶 60（→55 岁）
//   基准月之前出生的，按原法定年龄、不延迟
void cfg_retire_ymd(int *ry, int *rm, int *rd)
{
    int base_age, base_y = 1965, step = 4, cap = 36;
    if (s_cfg.sex == 0) {
        base_age = 60;
        base_y = 1965; step = 4; cap = 36;
    } else if (s_cfg.fem_role == 0) {
        base_age = 55;
        base_y = 1970; step = 4; cap = 36;
    } else {
        base_age = 50;
        base_y = 1975; step = 2; cap = 60;
    }

    int months_from_base = (s_cfg.by - base_y) * 12 + (s_cfg.bm - 1);
    int delay = 0;
    if (months_from_base >= 0) {
        delay = months_from_base / step + 1;
        if (delay > cap) delay = cap;
    }

    int y  = s_cfg.by + base_age;
    int mo = s_cfg.bm + delay;
    y  += (mo - 1) / 12;
    mo  = (mo - 1) % 12 + 1;
    int d = s_cfg.bd;
    int dim = days_in_month(y, mo);
    if (d > dim) d = dim;

    if (ry) *ry = y;
    if (rm) *rm = mo;
    if (rd) *rd = d;
}
