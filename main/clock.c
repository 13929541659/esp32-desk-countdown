// clock.c —— 作息状态机（时段来自 cfg 配置）+ 退休倒计时（按生日法定计算）
#include "clock.h"
#include "holiday.h"
#include "cfg.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int today_sec(const struct tm *t)
{
    return t->tm_hour * 3600 + t->tm_min * 60 + t->tm_sec;
}

// 下一个工作日「上班时刻」的 epoch（从今天起向后扫描最多 8 天）
static time_t next_work_start(const struct tm *now)
{
    app_cfg_t *cfg = cfg_get();
    struct tm d = *now;
    struct tm nowc = *now;
    time_t now_ep = mktime(&nowc);
    for (int i = 0; i <= 8; i++) {
        struct tm cand = d;
        cand.tm_hour = cfg->w[0][0];
        cand.tm_min  = cfg->w[0][1];
        cand.tm_sec  = 0;
        time_t ep = mktime(&cand);
        if (holiday_is_workday(&cand) && ep > now_ep) return ep;
        d.tm_mday += 1;
        d.tm_hour = 0; d.tm_min = 0; d.tm_sec = 0;
        mktime(&d);
    }
    return 0;
}

void clock_update(app_clock_t *c)
{
    app_cfg_t *cfg = cfg_get();
    time_t now = time(NULL);
    localtime_r(&now, &c->now);

    bool workday = holiday_is_workday(&c->now);

    const int am_in  = (int)cfg_wsec(0);   // 上班
    const int am_out = (int)cfg_wsec(1);   // 午休开始
    const int pm_in  = (int)cfg_wsec(2);   // 午休结束
    const int pm_out = (int)cfg_wsec(3);   // 下班
    const int ns = today_sec(&c->now);

    c->aux_sec = 0;
    c->pm_end_sec = 0;
    c->to_work_sec = 0;

    if (!workday) {
        c->state = STATE_REST;
        // 休息日主数字改为「距下次上班」倒计时，别停在 00:00:00
        c->to_work_sec = (long)(next_work_start(&c->now) - now);
        if (c->to_work_sec < 0) c->to_work_sec = 0;
        c->main_sec = c->to_work_sec;
    } else if (ns < am_in) {
        c->state = STATE_BEFORE_WORK;
        c->main_sec = am_in - ns;
        c->aux_sec = am_out - ns;
        c->pm_end_sec = pm_out - ns;
    } else if (ns < am_out) {
        c->state = STATE_MORNING;
        c->main_sec = am_out - ns;
        c->aux_sec = pm_out - ns;
        c->pm_end_sec = pm_out - ns;
    } else if (ns < pm_in) {
        c->state = STATE_LUNCH;
        c->main_sec = pm_in - ns;
        c->aux_sec = pm_out - ns;
        c->pm_end_sec = pm_out - ns;
    } else if (ns < pm_out) {
        c->state = STATE_AFTERNOON;
        c->main_sec = pm_out - ns;
        c->pm_end_sec = pm_out - ns;
    } else {
        c->state = STATE_AFTER_WORK;
        c->main_sec = ns - pm_out;
        c->to_work_sec = (long)(next_work_start(&c->now) - now);
        if (c->to_work_sec < 0) c->to_work_sec = 0;
    }

    // 退休目标日：按生日 + 法定渐进延迟自动推算（cfg.c）
    int ry, rm, rd;
    cfg_retire_ymd(&ry, &rm, &rd);
    c->retire_y = ry; c->retire_m = rm; c->retire_d = rd;

    struct tm rt = {0};
    rt.tm_year = ry - 1900;
    rt.tm_mon  = rm - 1;
    rt.tm_mday = rd;
    rt.tm_hour = 0; rt.tm_min = 0; rt.tm_sec = 0;
    time_t retire = mktime(&rt);
    long diff = (long)(retire - now);
    if (diff < 0) diff = 0;
    c->retire_days = (int)(diff / 86400);
    c->retire_hours = (int)(diff / 3600);   // 距退休总小时数（与天数并列播报/显示）
    c->retire_sec = diff;                   // 界面显示小数位用，播报仍取整数
}
