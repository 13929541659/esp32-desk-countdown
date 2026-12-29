// cfg.h —— 用户配置（NVS 持久化）：称谓 / 生日 / 作息 / WiFi
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define CFG_MAGIC 0x4346   // 'CF'

// 称谓枚举（与字库、网页下拉一致）
enum {
    TITLE_XIANSHENG = 0,   // 先生
    TITLE_NVSHI,           // 女士
    TITLE_DAYE,            // 大爷
    TITLE_APO,             // 阿婆
    TITLE_XIAOJIE,         // 小姐
    TITLE_XIAOGE,          // 小哥
    TITLE_COUNT
};
extern const char *CFG_TITLE_CN[TITLE_COUNT];

typedef struct {
    uint16_t magic;
    char     surname[12];      // 姓（UTF-8，1~3 字）
    uint8_t  title;            // TITLE_*
    uint8_t  sex;              // 0 男 / 1 女
    uint8_t  fem_role;         // 女性身份：0 管理/干部（原 55） / 1 工人（原 50）
    uint16_t by;               // 出生年
    uint8_t  bm, bd;           // 出生月/日
    uint8_t  w[4][2];          // 0 上班 / 1 午休开始 / 2 午休结束 / 3 下班  [时,分]
    char     ssid[33];
    char     pass[65];
} app_cfg_t;

void        cfg_init(void);                 // 开机调用：加载 NVS，缺省则写默认值
app_cfg_t *cfg_get(void);                   // 取当前配置（可写，改完要 cfg_save）
bool        cfg_save(void);                 // 落盘
void        cfg_reset(void);                // 恢复默认

// 组合称谓，例如 "谢先生" / "林大爷"
const char *cfg_name(void);
// 按中国现行法定退休（含 2025 起渐进延迟）算退休日
void        cfg_retire_ymd(int *y, int *m, int *d);
// 便捷：某时刻的"当天秒数"
int         cfg_wsec(int idx);

// 校验：返回 0 表示合法
int         cfg_validate(const app_cfg_t *c);
