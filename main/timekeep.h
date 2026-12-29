// timekeep.h —— 时间掉电持久化（NVS）：上电即恢复上次时间，联网 SNTP 仅做校准
#pragma once

// 初始化：从 NVS 读取上次保存的 epoch，若有效立即 settimeofday（须在 nvs_flash_init 之后调用）
void timekeep_init(void);

// 主循环低频调用（约 100ms 节拍里调用）：每 ~20s 写入一次 NVS；检测到 SNTP 校时跳变立即写入
void timekeep_tick(void);