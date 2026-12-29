// holiday.h —— 节假日判断：timor.tech 接口，失败兜底为周一至周五工作日。
#pragma once
#include <stdbool.h>
#include <time.h>

// 返回 true = 工作日；false = 休息日（周末 / 法定节假日 / 调休放假）
// 只读后台缓存，不在主循环里发起网络请求。
bool holiday_is_workday(const struct tm *t);

// 后台任务调用：拉取当日类型并刷新缓存（含 HTTP / 解析）。
// 返回 true=接口成功并解析；false=失败（已按工作日兜底），调用方应尽快重试。
bool holiday_refresh(const struct tm *t);
