// net.c —— WiFi STA（单组配置，来自 NVS）+ AP 热点（供网页配置）+ SNTP 对时
#include "net.h"
#include "cfg.h"
#include "config.h"

#include <string.h>
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"

static const char *TAG = "net";

#define RETRY_MAX      3
#define SLOW_RETRY_MS  15000

static net_state_t s_state = NET_IDLE;
static bool       s_sntp_started = false;
static int        s_retry = 0;
static bool       s_gave_up = false;
static net_status_t s_st = {0};
static esp_timer_handle_t s_slow_retry;
static esp_netif_t *s_ap_netif = NULL;

static void apply_cfg(void)
{
    app_cfg_t *c = cfg_get();
    wifi_config_t wc = {0};
    strncpy((char *)wc.sta.ssid, c->ssid, 32);
    strncpy((char *)wc.sta.password, c->pass, 64);
    wc.sta.threshold.authmode = WIFI_AUTH_OPEN;     // 容忍 WPA/WPA3/PMF 混合
    wc.sta.pmf_cfg.capable = true;
    wc.sta.pmf_cfg.required = false;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
}

static void start_sntp_once(void)
{
    if (s_sntp_started) return;
    s_sntp_started = true;
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, SNTP_SERVER);
    esp_sntp_setservername(1, "ntp.aliyun.com");
    esp_sntp_setservername(2, "cn.pool.ntp.org");
    esp_sntp_init();
    ESP_LOGI(TAG, "SNTP started (%s)", SNTP_SERVER);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        s_state = NET_CONNECTING;
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *d = (const wifi_event_sta_disconnected_t *)data;
        uint8_t rsn = d ? d->reason : 0;
        if (rsn == 8 || rsn == 0) return;   // 主动断开，不算失败
        ESP_LOGW(TAG, "disconnected reason=%u", (unsigned)rsn);
        s_st.ssid[0] = 0;

        s_retry++;
        if (s_retry > RETRY_MAX) {
            s_retry = 0;
            s_gave_up = true;
            s_state = NET_FAILED;
        } else {
            s_state = NET_CONNECTING;
            esp_wifi_connect();
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_retry = 0;
        s_gave_up = false;
        s_state = NET_CONNECTED;

        wifi_ap_record_t ap;
        int rssi = 0;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            memcpy(s_st.ssid, ap.ssid, 32); s_st.ssid[32] = 0;
            rssi = ap.rssi;
        }
        esp_netif_t *nif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");

        // 备用公共 DNS，家庭路由解析不稳时兜底
        esp_netif_dns_info_t dns = {0};
        if (nif && esp_netif_str_to_ip4("114.114.114.114", &dns.ip.u_addr.ip4) == ESP_OK) {
            dns.ip.type = ESP_IPADDR_TYPE_V4;
            esp_netif_set_dns_info(nif, ESP_NETIF_DNS_BACKUP, &dns);
        }
        start_sntp_once();
        ESP_LOGI(TAG, "connected ssid=%s rssi=%d", s_st.ssid, rssi);
    }
}

static void slow_retry_cb(void *arg)
{
    if (s_state != NET_FAILED || !s_gave_up) return;
    // 有配置就继续试（用户可能刚把路由器打开/改了密码）
    s_retry = 0;
    s_gave_up = false;
    apply_cfg();
    s_state = NET_CONNECTING;
    esp_wifi_connect();
}

static void start_ap(void)
{
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if (!s_ap_netif) return;

    wifi_config_t ac = {0};
    strncpy((char *)ac.ap.ssid, AP_SSID, 32);
    strncpy((char *)ac.ap.password, AP_PASS, 64);
    ac.ap.ssid_len = strlen(AP_SSID);
    ac.ap.channel = 6;
    ac.ap.max_connection = 2;
    ac.ap.authmode = (strlen(AP_PASS) >= 8) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_AP, &ac);
    ESP_LOGI(TAG, "AP up: %s / %s", AP_SSID, AP_PASS);
}

void net_init(void)
{
    // NVS（协议栈依赖）
    esp_err_t nvs = nvs_flash_init();
    if (nvs == ESP_ERR_NVS_NO_FREE_PAGES || nvs == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();     // AP netif 在 start_ap() 里建

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    // AP + STA 同时开：手机连热点随时可改配置，STA 连上就正常联网
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    apply_cfg();
    start_ap();
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    const esp_timer_create_args_t tc = {
        .callback = &slow_retry_cb, .name = "wifi_retry",
        .dispatch_method = ESP_TIMER_TASK, .skip_unhandled_events = true,
    };
    if (esp_timer_create(&tc, &s_slow_retry) == ESP_OK)
        esp_timer_start_periodic(s_slow_retry, SLOW_RETRY_MS * 1000);

    ESP_ERROR_CHECK(esp_wifi_start());

    s_state = NET_CONNECTING;
    ESP_LOGI(TAG, "WiFi init, ssid=%s", cfg_get()->ssid);
}

net_status_t net_get_status(void)
{
    s_st.state = s_state;
    time_t now = time(NULL);
    bool epoch_ok = (now >= 1735689600);
    bool sntp_ok  = (esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED);
    s_st.time_synced = epoch_ok || sntp_ok;
    return s_st;
}

const char *net_state_text(void)
{
    switch (s_state) {
    case NET_CONNECTED: return "已连接";
    case NET_CONNECTING: return "连接中";
    default: return "未连接";
    }
}

// 配置页地址：STA 有 IP 就给出局域网地址，否则用热点地址
void net_ip_str(char *buf, int n)
{
    esp_netif_ip_info_t ip;
    if (s_state == NET_CONNECTED) {
        esp_netif_t *nif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if (nif && esp_netif_get_ip_info(nif, &ip) == ESP_OK && ip.ip.addr != 0) {
            snprintf(buf, n, IPSTR, IP2STR(&ip.ip));
            return;
        }
    }
    snprintf(buf, n, "192.168.4.1");
}
