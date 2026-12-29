// clock.h —— 上下班（上午/午休/下午三段）/ 休息日状态机 + 退休倒计时
#pragma once
#include <stdbool.h>
#include <time.h>

typedef enum {
    STATE_BEFORE_WORK = 0,  // 上班前（< 08:30）：距上午上班
    STATE_MORNING,          // 上午班中（08:30-12:30）：距中午下班 + 距下午下班
    STATE_LUNCH,            // 午休（12:30-13:30）：距下午上班 + 距下午下班
    STATE_AFTERNOON,        // 下午班中（13:30-17:30）：距下午下班
    STATE_AFTER_WORK,       // 下班后：已下班时长 + 距下次上班
    STATE_REST,             // 休息日
} app_state_t;

typedef struct {
    app_state_t state;
    struct tm   now;
    long        main_sec;      // 主倒计时：上班前→上午上班；上午→中午下班；午休→下午上班；
                               //           下午→下午下班；下班后→已下班时长
    long        aux_sec;       // 副倒计时（面板小字/播报第二句）：上班前→中午下班；
                               //           上午/午休→下午下班；其余 0
    long        pm_end_sec;    // 距今日 17:30 下班秒数（仅工作日 17:30 前有效，否则 0）
    long        to_work_sec;   // 距下次上班秒（下班后 / 休息日）
    int         retire_days;   // 距退休天数
    int         retire_hours;  // 距退休总小时数
    long        retire_sec;    // 距退休总秒数（仅用于界面显示小数位，播报仍用整数）
    int         retire_y, retire_m, retire_d;   // 法定退休日（按配置生日自动算）
} app_clock_t;

void clock_update(app_clock_t *c);