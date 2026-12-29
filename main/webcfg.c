// webcfg.c —— 内置网页配置界面（称谓 / 生日 / 作息 / WiFi）
//   GET  /       配置页（暗色，预填当前值）
//   POST /save   保存并重启
//   POST /reset  恢复默认
//   强制门户：连上 AP 后任意域名被 DNS 劫持到本机，任意未知路径 302 回设置页，
//             手机/电脑会自动弹出"登录网络"并打开配置页。
#include "webcfg.h"
#include "cfg.h"
#include "net.h"
#include "config.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_wifi.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "lwip/errno.h"

static const char *TAG = "web";

// 支持自由输入：不再限制在名单内。此表保留作字库覆盖范围的参考（tools/font_gen.py 的 CN_SET）。
static const char *SURNAMES __attribute__((unused)) =
    "王李张刘陈杨黄赵吴周徐孙马朱胡郭何高林罗郑梁谢宋唐许韩冯邓曹彭曾肖田董袁潘于蒋蔡"
    "余杜叶程苏魏吕丁任沈姚卢姜崔钟谭陆汪范金石廖贾夏韦付方白邹孟熊秦邱江尹薛闫段雷侯"
    "龙史陶黎贺顾毛郝龚邵万钱严覃武戴莫孔向汤";

static char  s_page[12288];
static size_t s_len;

static void P(const char *fmt, ...)
{
    if (s_len >= sizeof(s_page) - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(s_page + s_len, sizeof(s_page) - s_len, fmt, ap);
    va_end(ap);
    if (n > 0) s_len += (size_t)n;
    if (s_len >= sizeof(s_page)) s_len = sizeof(s_page) - 1;
}

static void esc(const char *s, char *o, size_t n)
{
    size_t j = 0;
    for (; s && *s; s++) {
        const char *r = NULL;
        switch (*s) {
        case '&':  r = "&amp;";  break;
        case '<':  r = "&lt;";   break;
        case '>':  r = "&gt;";   break;
        case '"':  r = "&quot;"; break;
        case '\'': r = "&#39;";  break;
        default:   break;
        }
        if (r) {
            size_t rl = strlen(r);
            if (j + rl + 1 > n) break;
            memcpy(o + j, r, rl);
            j += rl;
        } else {
            if (j + 2 > n) break;
            o[j++] = *s;
        }
    }
    o[j] = 0;
}

// 按字节上限截断 UTF-8 串，不会切开一个字符；返回可用长度
static int utf8_fit(const char *s, int maxbytes)
{
    int n = 0;
    while (s[n] && n < maxbytes) {
        unsigned char c = (unsigned char)s[n];
        int step = (c < 0x80) ? 1 : (c >= 0xF0 ? 4 : (c >= 0xE0 ? 3 : (c >= 0xC0 ? 2 : 1)));
        if (n + step > maxbytes) break;
        int ok = 1;
        for (int k = 1; k < step; k++)
            if (((unsigned char)s[n + k] & 0xC0) != 0x80) { ok = 0; break; }
        if (!ok) break;
        n += step;
    }
    return n;
}

static const char *CSS =    "<style>"
    "*{box-sizing:border-box}"
    "body{margin:0;padding:18px 14px 40px;background:#0d1117;color:#c9d6e4;"
    "font-family:-apple-system,'PingFang SC','Microsoft YaHei',sans-serif;font-size:15px}"
    "h1{font-size:19px;margin:0 0 4px;color:#8fd6ff;letter-spacing:1px}"
    ".sub{color:#5d7085;font-size:12px;margin:0 0 18px;line-height:1.6}"
    "form{max-width:520px;margin:0 auto}"
    "fieldset{border:1px solid #1e2a38;border-radius:12px;padding:12px 14px 16px;margin:0 0 14px;"
    "background:linear-gradient(180deg,#131a24,#0e141c)}"
    "legend{color:#7fa4c4;font-size:12px;letter-spacing:1px;padding:0 6px}"
    "label{display:block;margin:10px 0 0}"
    ".lb{display:block;color:#7b8fa4;font-size:12px;margin-bottom:5px;letter-spacing:.5px}"
    "input,select{width:100%;padding:10px 12px;border-radius:9px;border:1px solid #26374a;"
    "background:#0a0f16;color:#dce8f4;font-size:15px;outline:none}"
    "input:focus,select:focus{border-color:#3aa0d8;box-shadow:0 0 0 2px rgba(58,160,216,.18)}"
    ".row{display:flex;gap:10px;flex-wrap:wrap}"
    ".row>*{flex:1 1 44%;min-width:0}"
    "input[type=time]{min-width:0;padding:10px 6px;text-align:center}"
    ".ret{margin:12px 0 0;padding:10px 12px;border-radius:9px;background:#0a1622;"
    "border:1px solid #1b3348;color:#7fe3c0;font-size:13px}"
    "button{width:100%;margin-top:6px;padding:13px;border:0;border-radius:11px;font-size:16px;"
    "font-weight:600;letter-spacing:1px;color:#04121c;cursor:pointer;"
    "background:linear-gradient(180deg,#63d2ff,#2fa3d8)}"
    "button:active{transform:translateY(1px)}"
    ".ghost{background:#16202c;color:#8ba3ba;margin-top:10px}"
    ".scan{margin:8px 0 2px}"
    ".ap{display:flex;justify-content:space-between;align-items:center;gap:10px;"
    "padding:11px 12px;margin:7px 0;border-radius:10px;background:#101922;"
    "border:1px solid #1d2a38;font-size:14px;cursor:pointer}"
    ".ap:active{background:#17222e;border-color:#3aa0d8}"
    ".ap b{font-weight:500;color:#dce8f4;word-break:break-all}"
    ".ap .rs{flex:none;color:#7fb2ff;font-size:12px;letter-spacing:0}"
    ".ap.on b{color:#7fe3c0}"
    ".hint{color:#5d7085;font-size:12px;margin:8px 0 0;line-height:1.6}"
    "</style>";

static void page_head(const char *title)
{
    char ip[24];
    net_ip_str(ip, sizeof(ip));
    s_len = 0;
    P("<!doctype html><html lang='zh'><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>%s</title>%s</head><body>", title, CSS);
}

// 法定退休日（与 cfg.c 同算法，供页面即时预览）
static const char *JS_RETIRE =
    "<script>"
    "function calc(){"
    "var f=document.forms[0],b=f.birth.value;if(!b)return;"
    "var by=+b.slice(0,4),bm=+b.slice(5,7),bd=+b.slice(8,10);"
    "var sex=f.sex.value,role=f.fem_role.value,age,baseY,step,cap;"
    "if(sex=='0'){age=60;baseY=1965;step=4;cap=36;}"
    "else if(role=='0'){age=55;baseY=1970;step=4;cap=36;}"
    "else{age=50;baseY=1975;step=2;cap=60;}"
    "var m=(by-baseY)*12+(bm-1),d=0;"
    "if(m>=0){d=Math.floor(m/step)+1;if(d>cap)d=cap;}"
    "var y=by+age,mo=bm+d;"
    "y+=Math.floor((mo-1)/12);mo=(mo-1)%12+1;"
    "var dim=new Date(y,mo,0).getDate();if(bd>dim)bd=dim;"
    "function z(n){return n<10?'0'+n:''+n;}"
    "var txt=y+'-'+z(mo)+'-'+z(bd)+'\\u00a0\\u00a0（'+(age+Math.floor(d/12))+'岁'+(d%12)+'个月）';"
    "document.getElementById('rt').textContent='法定退休日：'+txt;"
    "}"
    "</script>";

static const char *JS_SCAN =
    "<script>"
    "function sd(){return document.getElementById('scl');}"
    "function pick(x){"
    "document.querySelector(\"input[name=ssid]\").value=x.s;"
    "if(x.o)document.querySelector(\"input[name=pass]\").value='';"
    "var k=sd().children;for(var i=0;i<k.length;i++)k[i].className='ap';"
    "}"
    "function doScan(){"
    "var b=document.getElementById('scb'),l=sd();"
    "if(b.disabled)return;"
    "b.disabled=true;b.textContent='扫描中…请稍等';l.innerHTML='';"
    "var n=0;"
    "(function tick(){"
    "fetch('/scan',{cache:'no-store'}).then(function(r){return r.json();}).then(function(a){"
    "if(!a||!a.length){b.disabled=false;b.textContent='搜索附近 WiFi';"
    "l.innerHTML=\"<p class='hint'>没扫到热点，靠近路由器再试。</p>\";return;}"
    "a.forEach(function(x){"
    "var d=document.createElement('div');d.className='ap';"
    "var nm=document.createElement('b');nm.textContent=x.s;"
    "var rs=document.createElement('span');rs.className='rs';"
    "rs.textContent=(x.a>2?'\\u25cf\\u25cf\\u25cf':(x.a>1?'\\u25cf\\u25cf\\u25cb':'\\u25cf\\u25cb\\u25cb'))"
    "+' '+(x.o?'开放':(x.r+'dBm'));"
    "d.appendChild(nm);d.appendChild(rs);"
    "d.onclick=function(){pick(x);d.className='ap on';};"
    "l.appendChild(d);"
    "});"
    "b.disabled=false;b.textContent='重新搜索 WiFi';"
    "}).catch(function(){"
    "if(++n<2){setTimeout(tick,900);}else{b.disabled=false;b.textContent='搜索附近 WiFi';"
    "l.innerHTML=\"<p class='hint'>扫描时热点断开，请再点一次。</p>\";}"
    "});"
    "})();"
    "}"
    "</script>";

static void render_form(const char *msg)
{
    app_cfg_t *c = cfg_get();
    char es[64];
    int ry, rm, rd;
    cfg_retire_ymd(&ry, &rm, &rd);

    page_head("倒计时 · 设置");
    P("<h1>倒计时 · 设置</h1>");
    char ip[24];
    net_ip_str(ip, sizeof(ip));
    if (strlen(AP_PASS) >= 8)
        P("<p class='sub'>配置地址 <b style='color:#8fd6ff'>http://%s</b>"
          "　·　也可连热点 <b style='color:#8fd6ff'>%s</b>（密码 %s）</p>", ip, AP_SSID, AP_PASS);
    else
        P("<p class='sub'>配置地址 <b style='color:#8fd6ff'>http://%s</b>"
          "　·　也可连热点 <b style='color:#8fd6ff'>%s</b>（开放网络，无密码）</p>", ip, AP_SSID);
    if (msg && msg[0]) P("<p class='ret'>%s</p>", msg);
    P("<form method='post' action='/save'>");

    // 称谓
    P("<fieldset><legend>称谓</legend>");
    esc(c->surname, es, sizeof(es));
    P("<label><span class='lb'>姓氏 / 名字</span><input name='surname' value='%s' "
      "maxlength='8' placeholder='中文或英文都行，如 谢 / 欧阳 / Xie' autocomplete='off'></label>", es);
    P("<p class='hint'>不限制名单，直接输入即可；屏幕上最多排 3 个汉字或 11 个英文字符，"
      "超出的部分会被截掉。</p>");
    P("<div class='row'><label><span class='lb'>称谓</span><select name='title'>");
    for (int i = 0; i < TITLE_COUNT; i++)
        P("<option value='%d'%s>%s</option>", i,
          (c->title == i) ? " selected" : "", CFG_TITLE_CN[i]);
    P("</select></label>");
    P("<label><span class='lb'>性别</span><select name='sex' onchange='calc()'>");
    P("<option value='0'%s>男</option>", c->sex == 0 ? " selected" : "");
    P("<option value='1'%s>女</option>", c->sex == 1 ? " selected" : "");
    P("</select></label></div>");
    P("<label><span class='lb'>女性身份（仅女性生效，用于法定退休年龄）</span>"
      "<select name='fem_role' onchange='calc()'>");
    P("<option value='0'%s>管理岗 / 干部（原 55 岁）</option>", c->fem_role == 0 ? " selected" : "");
    P("<option value='1'%s>工人岗（原 50 岁）</option>", c->fem_role == 1 ? " selected" : "");
    P("</select></label>");
    P("<label><span class='lb'>出生日期</span>"
      "<input type='date' name='birth' value='%04d-%02d-%02d' min='1940-01-01' max='2020-12-31' "
      "onchange='calc()'></label>", c->by, c->bm, c->bd);
    P("<p class='ret' id='rt'>法定退休日：%04d-%02d-%02d</p>", ry, rm, rd);
    P("</fieldset>");

    // 作息
    P("<fieldset><legend>作息时间</legend><div class='row'>");
    const char *names[4] = { "上班", "午休开始", "午休结束", "下班" };
    for (int i = 0; i < 4; i++)
        P("<label><span class='lb'>%s</span><input type='time' name='w%d' value='%02d:%02d'></label>",
          names[i], i, c->w[i][0], c->w[i][1]);
    P("</div></fieldset>");

    // WiFi
    P("<fieldset><legend>WiFi</legend>");
    esc(c->ssid, es, sizeof(es));
    P("<label><span class='lb'>名称 SSID</span><input name='ssid' value='%s' maxlength='32' "
      "autocomplete='off'></label>", es);
    P("<button type='button' class='ghost scan' id='scb' onclick='doScan()'>搜索附近 WiFi</button>");
    P("<div id='scl'></div>");
    P("<p class='hint' id='sch'>点上面的按钮会主动扫描附近热点，"
      "扫描的 2 秒左右板子热点会短暂断开，页面可能卡住，稍等一下或刷新即可。</p>");
    esc(c->pass, es, sizeof(es));
    P("<label><span class='lb'>密码</span><input name='pass' value='%s' maxlength='64' "
      "autocomplete='off'></label>", es);
    P("</fieldset>");

    P("<button type='submit'>保存并重启</button>");
    P("</form>");
    P("<form method='post' action='/reset'><button class='ghost' type='submit'>恢复出厂默认</button></form>");
    P("%s", JS_RETIRE);   // 内含 % 运算符，必须走 %s 输出
    P("%s", JS_SCAN);
    P("</body></html>");
}

// ---------- 解析 x-www-form-urlencoded ----------
static int url_decode(const char *s, int len, char *o, int on)
{
    int j = 0;
    for (int i = 0; i < len && j < on - 1; i++) {
        if (s[i] == '+') { o[j++] = ' '; }
        else if (s[i] == '%' && i + 2 < len) {
            char h[3] = {s[i + 1], s[i + 2], 0};
            o[j++] = (char)strtol(h, NULL, 16);
            i += 2;
        } else o[j++] = s[i];
    }
    o[j] = 0;
    return j;
}

static bool get_field(const char *body, int blen, const char *key, char *out, int on)
{
    int kl = (int)strlen(key);
    const char *p = body;
    const char *end = body + blen;
    while (p < end) {
        const char *amp = memchr(p, '&', (size_t)(end - p));
        const char *seg_end = amp ? amp : end;
        const char *eq = memchr(p, '=', (size_t)(seg_end - p));
        if (eq && (int)(eq - p) == kl && memcmp(p, key, (size_t)kl) == 0) {
            url_decode(eq + 1, (int)(seg_end - eq - 1), out, on);
            return true;
        }
        if (!amp) break;
        p = amp + 1;
    }
    return false;
}

static int parse_hhmm(const char *s, int *h, int *m)
{
    int hh = 0, mm = 0;
    if (sscanf(s, "%d:%d", &hh, &mm) != 2) return -1;
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59) return -1;
    *h = hh; *m = mm;
    return 0;
}

static void reboot_cb(void *arg) { (void)arg; esp_restart(); }

static void restart_later(int sec)
{
    esp_timer_handle_t t;
    const esp_timer_create_args_t a = {
        .callback = &reboot_cb, .name = "reboot",
        .dispatch_method = ESP_TIMER_TASK,
    };
    if (esp_timer_create(&a, &t) == ESP_OK) esp_timer_start_once(t, (uint64_t)sec * 1000000ULL);
}

static esp_err_t root_get(httpd_req_t *req)
{
    render_form(NULL);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, s_page, (ssize_t)s_len);
}

static esp_err_t simple_page(httpd_req_t *req, const char *title, const char *msg)
{
    page_head(title);
    P("<h1>%s</h1><p class='sub'>%s</p>"
      "<p><a href='/' style='color:#63d2ff'>返回设置页</a></p></body></html>", title, msg);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, s_page, (ssize_t)s_len);
}

static esp_err_t save_post(httpd_req_t *req)
{
    static char body[1024];
    int total = req->content_len;
    if (total <= 0 || total >= (int)sizeof(body)) {
        return simple_page(req, "提交失败", "内容过长或为空。");
    }
    int got = 0;
    while (got < total) {
        int r = httpd_req_recv(req, body + got, total - got);
        if (r <= 0) break;
        got += r;
    }
    body[got] = 0;

    app_cfg_t nc = *cfg_get();     // 以当前配置为底，逐项覆盖
    char v[128];

    if (get_field(body, got, "surname", v, sizeof(v)) && v[0]) {
        // 自由输入（中文 / 英文都行），只按屏幕宽度截断，不切断 UTF-8 字符
        int n = utf8_fit(v, (int)sizeof(nc.surname) - 1);
        if (n <= 0) return simple_page(req, "保存失败", "名字不能为空。");
        memcpy(nc.surname, v, (size_t)n);
        nc.surname[n] = 0;
    }
    if (get_field(body, got, "title", v, sizeof(v)))     nc.title    = (uint8_t)atoi(v);
    if (get_field(body, got, "sex", v, sizeof(v)))       nc.sex      = (uint8_t)atoi(v);
    if (get_field(body, got, "fem_role", v, sizeof(v)))  nc.fem_role = (uint8_t)atoi(v);
    if (get_field(body, got, "birth", v, sizeof(v))) {
        int y, mo, d;
        if (sscanf(v, "%d-%d-%d", &y, &mo, &d) == 3) { nc.by = (uint16_t)y; nc.bm = (uint8_t)mo; nc.bd = (uint8_t)d; }
    }
    for (int i = 0; i < 4; i++) {
        char key[8];
        snprintf(key, sizeof(key), "w%d", i);
        if (get_field(body, got, key, v, sizeof(v))) {
            int h, m;
            if (parse_hhmm(v, &h, &m) == 0) { nc.w[i][0] = (uint8_t)h; nc.w[i][1] = (uint8_t)m; }
        }
    }
    if (get_field(body, got, "ssid", v, sizeof(v))) {
        strncpy(nc.ssid, v, sizeof(nc.ssid) - 1); nc.ssid[sizeof(nc.ssid) - 1] = 0;
    }
    if (get_field(body, got, "pass", v, sizeof(v))) {
        strncpy(nc.pass, v, sizeof(nc.pass) - 1); nc.pass[sizeof(nc.pass) - 1] = 0;
    }

    int err = cfg_validate(&nc);
    if (err != 0) {
        const char *why = "参数不合法。";
        switch (err) {
        case -2: why = "出生年份超出范围（1940—2020）。"; break;
        case -3: why = "出生月份不合法。"; break;
        case -4: why = "出生日期不合法。"; break;
        case -5: why = "时间格式不合法。"; break;
        case -6: why = "作息时间顺序错误：应为 上班 &lt; 午休开始 ≤ 午休结束 &lt; 下班。"; break;
        default: break;
        }
        return simple_page(req, "保存失败", why);
    }

    *cfg_get() = nc;
    if (!cfg_save()) return simple_page(req, "保存失败", "写入存储失败，请重试。");

    ESP_LOGI(TAG, "cfg updated from web, rebooting");
    restart_later(2);
    return simple_page(req, "已保存", "设置已保存，设备将重启生效（约 2 秒）。");
}

static esp_err_t reset_post(httpd_req_t *req)
{
    cfg_reset();
    ESP_LOGI(TAG, "cfg reset from web, rebooting");
    restart_later(2);
    return simple_page(req, "已恢复默认", "已恢复出厂默认，设备将重启生效（约 2 秒）。");
}

// ---------------- 强制门户：DNS 劫持 + 未知路径 302 ----------------
// 只应答来自 AP 子网（192.168.4.x）的查询，STA 侧 DNS 仍走 lwip 客户端，互不干扰。
static void dns_hijack_task(void *arg)
{
    (void)arg;
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        ESP_LOGE(TAG, "dns socket fail");
        vTaskDelete(NULL);
        return;
    }
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        ESP_LOGE(TAG, "dns bind fail errno=%d", errno);
        close(s);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "dns hijack on udp:53");

    static uint8_t in[512];
    static uint8_t out[600];
    for (;;) {
        struct sockaddr_in from;
        socklen_t fl = sizeof(from);
        int n = recvfrom(s, in, sizeof(in), 0, (struct sockaddr *)&from, &fl);
        if (n < 12) continue;
        uint32_t ip = ntohl(from.sin_addr.s_addr);
        if (((ip >> 24) & 0xFF) != 192 || ((ip >> 16) & 0xFF) != 168 || ((ip >> 8) & 0xFF) != 4) continue;

        // 解析 question 段：跳过 QNAME，再越过 QTYPE/QCLASS
        int q = 12;
        while (q < n && in[q] != 0) q += (int)in[q] + 1;
        q += 1;
        if (q + 4 > n) continue;
        uint16_t qtype = (uint16_t)((in[q] << 8) | in[q + 1]);
        q += 4;
        if (q + 16 > (int)sizeof(out)) continue;

        memcpy(out, in, (size_t)q);
        out[2] = 0x81; out[3] = 0x80;          // QR=1 AA=1 RD=1 RA=1
        out[4] = 0; out[5] = 1;                // QDCOUNT 必须保持 1（保留 question）
        out[6] = 0; out[7] = (qtype == 1) ? 1 : 0;   // 只有 A 查询给答案
        out[8] = out[9] = out[10] = out[11] = 0;

        int len = q;
        if (qtype == 1) {
            uint8_t *p = out + q;
            *p++ = 0xC0; *p++ = 0x0C;                 // 名字指针 → question
            *p++ = 0x00; *p++ = 0x01;                 // TYPE A
            *p++ = 0x00; *p++ = 0x01;                 // CLASS IN
            *p++ = 0x00; *p++ = 0x00; *p++ = 0x00; *p++ = 60;   // TTL 60
            *p++ = 0x00; *p++ = 0x04;                 // RDLENGTH
            *p++ = 192; *p++ = 168; *p++ = 4; *p++ = 1;
            len = (int)(p - out);
        }
        sendto(s, out, len, 0, (struct sockaddr *)&from, fl);
    }
}

// ---------- 扫描附近 WiFi ----------
static void js_esc(const char *s, char *o, size_t n)
{
    size_t j = 0;
    for (; s && *s && j + 8 < n; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch == '"' || ch == '\\') { o[j++] = '\\'; o[j++] = (char)ch; }
        else if (ch < 0x20) { j += (size_t)snprintf(o + j, n - j, "\\u%04x", ch); }
        else o[j++] = (char)ch;
    }
    o[j] = 0;
}

// GET /scan → [{"s":"SSID","r":-65,"a":格子数,"o":是否开放}]
static esp_err_t scan_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");

    wifi_scan_config_t sc;
    memset(&sc, 0, sizeof(sc));
    sc.scan_type = WIFI_SCAN_TYPE_ACTIVE;
    sc.scan_time.active.min = 40;
    sc.scan_time.active.max = 90;
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) {
        ESP_LOGW(TAG, "scan start failed");
        return httpd_resp_send(req, "[]", 2);
    }

    uint16_t num = 24;
    wifi_ap_record_t *rec = calloc(num, sizeof(wifi_ap_record_t));
    if (!rec) return httpd_resp_send(req, "[]", 2);
    esp_wifi_scan_get_ap_records(&num, rec);

    char one[176];
    httpd_resp_send_chunk(req, "[", 1);
    int first = 1, cnt = 0;
    for (int i = 0; i < num; i++) {
        if (rec[i].ssid[0] == 0) continue;
        int dup = 0;
        for (int j = 0; j < i; j++)
            if (rec[j].ssid[0] && strcmp((const char *)rec[j].ssid, (const char *)rec[i].ssid) == 0) {
                dup = 1; break;
            }
        if (dup) continue;
        int bars = rec[i].rssi >= -55 ? 3 : (rec[i].rssi >= -70 ? 2 : 1);
        int isopen = (rec[i].authmode == WIFI_AUTH_OPEN) ? 1 : 0;
        char nm[40];
        js_esc((const char *)rec[i].ssid, nm, sizeof(nm));
        int n = snprintf(one, sizeof(one), "%s{\"s\":\"%s\",\"r\":%d,\"a\":%d,\"o\":%d}",
                         first ? "" : ",", nm, rec[i].rssi, bars, isopen);
        if (n > 0) httpd_resp_send_chunk(req, one, n);
        first = 0;
        if (++cnt >= 12) break;
    }
    httpd_resp_send_chunk(req, "]", 1);
    httpd_resp_send_chunk(req, NULL, 0);
    free(rec);
    ESP_LOGI(TAG, "scan: %d ap", cnt);
    return ESP_OK;
}

// 任意未知路径 → 302 到设置页（Android /generate_204、iOS /hotspot-detect.html、
// Windows /connecttest.txt 都会落到这里，从而触发系统的"登录网络"提示）
static esp_err_t redirect_any(httpd_req_t *req, httpd_err_code_t err)
{
    (void)err;
    char host[80] = "192.168.4.1";
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK || host[0] == 0)
        strcpy(host, "192.168.4.1");
    char loc[120];
    snprintf(loc, sizeof(loc), "http://%s/", host);
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", loc);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_send(req, "go", HTTPD_RESP_USE_STRLEN);
}

void webcfg_start(void)
{
    httpd_config_t conf = HTTPD_DEFAULT_CONFIG();
    conf.server_port = 80;
    conf.lru_purge_enable = true;
    conf.max_uri_handlers = 8;
    conf.stack_size = 6144;

    httpd_handle_t srv = NULL;
    if (httpd_start(&srv, &conf) != ESP_OK) {
        ESP_LOGE(TAG, "httpd start failed");
        return;
    }
    const httpd_uri_t u_root  = { .uri = "/",       .method = HTTP_GET,  .handler = root_get };
    const httpd_uri_t u_save  = { .uri = "/save",   .method = HTTP_POST, .handler = save_post };
    const httpd_uri_t u_reset = { .uri = "/reset",  .method = HTTP_POST, .handler = reset_post };
    const httpd_uri_t u_scan  = { .uri = "/scan",   .method = HTTP_GET,  .handler = scan_get };
    httpd_register_uri_handler(srv, &u_root);
    httpd_register_uri_handler(srv, &u_save);
    httpd_register_uri_handler(srv, &u_reset);
    httpd_register_uri_handler(srv, &u_scan);
    httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, redirect_any);

    xTaskCreate(dns_hijack_task, "dns53", 4096, NULL, 2, NULL);
    ESP_LOGI(TAG, "web cfg at http://192.168.4.1/ (AP %s), captive portal on", AP_SSID);
}
