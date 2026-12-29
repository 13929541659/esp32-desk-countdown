// net.h —— WiFi STA（双预置自动连接）+ SNTP 对时
#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    NET_IDLE = 0,
    NET_CONNECTING,
    NET_CONNECTED,
    NET_FAILED,
} net_state_t;

typedef struct {
    net_state_t state;
    bool        time_synced;
    char        ssid[33];
} net_status_t;

void          net_init(void);
net_status_t  net_get_status(void);
const char   *net_state_text(void);   // 已连接 / 连接中 / 未连接
void          net_ip_str(char *buf, int n);   // 配置页可达地址（STA IP 或 192.168.4.1）