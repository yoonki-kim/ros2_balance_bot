#include "balance_web.h"
#include "balance_dashboard_html.h"

#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/param.h>

#include "cJSON.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "BAL_WEB";

#define WIFI_SSID_MAX_LEN   32
#define WIFI_PASS_MAX_LEN   64
#define MAX_WS_CLIENTS      8
#define OTA_BUF_SIZE        4096
#define LOG_RING_SIZE       2048

#define WIFI_CONNECTED_BIT  BIT0
#define WIFI_FAIL_BIT       BIT1

static EventGroupHandle_t s_wifi_ev = NULL;
static int s_retry_num = 0;
static bool s_sta_connected = false;
static char s_ip_str[20] = "192.168.4.1";

static httpd_handle_t s_httpd = NULL;
static SemaphoreHandle_t s_ws_send_mtx = NULL;
static volatile bool s_ota_in_progress = false;
static portMUX_TYPE s_ws_mux = portMUX_INITIALIZER_UNLOCKED;
static int s_ws_fds[MAX_WS_CLIENTS] = {0};

static bool s_dns_running = false;
static vprintf_like_t s_old_vprintf = NULL;
static volatile bool s_in_log = false;

static portMUX_TYPE s_log_mux = portMUX_INITIALIZER_UNLOCKED;
static char s_log_ring[LOG_RING_SIZE];
static size_t s_log_head = 0;
static size_t s_log_count = 0;

static balance_web_ws_msg_cb_t     s_ws_msg_cb = NULL;
static balance_web_ws_connect_cb_t s_ws_conn_cb = NULL;
static balance_web_pre_ota_cb_t    s_pre_ota_cb = NULL;
static char s_app_version[24] = "v0.1.0";

static void add_ws_client(int fd)
{
    portENTER_CRITICAL(&s_ws_mux);
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] == fd) {
            portEXIT_CRITICAL(&s_ws_mux);
            return;
        }
    }
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] == 0) {
            s_ws_fds[i] = fd;
            break;
        }
    }
    portEXIT_CRITICAL(&s_ws_mux);
}

static void remove_ws_client(int fd)
{
    portENTER_CRITICAL(&s_ws_mux);
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] == fd) {
            s_ws_fds[i] = 0;
        }
    }
    portEXIT_CRITICAL(&s_ws_mux);
}

static bool is_captive_redirect(httpd_req_t *req)
{
    if (s_sta_connected || !s_dns_running) {
        return false;
    }
    if (strncmp(req->uri, "/api/", 5) == 0 ||
        strncmp(req->uri, "/ota", 4) == 0 ||
        strncmp(req->uri, "/ws", 3) == 0) {
        return false;
    }
    char host[128] = {0};
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK) {
        if (strstr(host, "192.168.4.1") != NULL ||
            (s_ip_str[0] != '\0' && strstr(host, s_ip_str) != NULL)) {
            return false;
        }
    }
    return true;
}

static esp_err_t redirect_handler(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

static esp_err_t index_get_handler(httpd_req_t *req)
{
    if (is_captive_redirect(req)) {
        return redirect_handler(req);
    }
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_send(req, balance_dashboard_html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t scan_get_handler(httpd_req_t *req)
{
    if (is_captive_redirect(req)) {
        return redirect_handler(req);
    }

    wifi_scan_config_t scan_cfg = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = false,
    };
    esp_err_t err = esp_wifi_scan_start(&scan_cfg, true);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "WiFi scan failed");
        return ESP_FAIL;
    }

    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);
    if (ap_count > 16) ap_count = 16;

    wifi_ap_record_t *aps = NULL;
    if (ap_count > 0) {
        aps = calloc(ap_count, sizeof(wifi_ap_record_t));
        if (!aps) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OOM");
            return ESP_FAIL;
        }
        esp_wifi_scan_get_ap_records(&ap_count, aps);
    }

    cJSON *arr = cJSON_CreateArray();
    for (int i = 0; i < ap_count; i++) {
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddStringToObject(obj, "ssid", (const char *)aps[i].ssid);
        cJSON_AddNumberToObject(obj, "rssi", aps[i].rssi);
        cJSON_AddItemToArray(arr, obj);
    }
    free(aps);

    char *json = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    if (!json) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "JSON error");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, json);
    cJSON_free(json);
    return ESP_OK;
}

static void restart_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1500));
    esp_restart();
}

static esp_err_t wifi_post_handler(httpd_req_t *req)
{
    if (is_captive_redirect(req)) {
        return redirect_handler(req);
    }

    char content[256] = {0};
    int len = MIN(req->content_len, (int)sizeof(content) - 1);
    int ret = httpd_req_recv(req, content, len);
    if (ret <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty body");
        return ESP_FAIL;
    }
    content[ret] = '\0';

    cJSON *root = cJSON_Parse(content);
    if (!root) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON");
        return ESP_FAIL;
    }

    const cJSON *j_ssid = cJSON_GetObjectItem(root, "ssid");
    const cJSON *j_pass = cJSON_GetObjectItem(root, "pass");
    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char pass[WIFI_PASS_MAX_LEN] = {0};

    if (cJSON_IsString(j_ssid) && j_ssid->valuestring) {
        strncpy(ssid, j_ssid->valuestring, sizeof(ssid) - 1);
    }
    if (cJSON_IsString(j_pass) && j_pass->valuestring) {
        strncpy(pass, j_pass->valuestring, sizeof(pass) - 1);
    }
    cJSON_Delete(root);

    if (strlen(ssid) == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID is required");
        return ESP_FAIL;
    }

    nvs_handle_t h;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &h);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "NVS open failed");
        return ESP_FAIL;
    }
    nvs_set_str(h, "wifi_ssid", ssid);
    nvs_set_str(h, "wifi_pass", pass);
    nvs_commit(h);
    nvs_close(h);

    ESP_LOGI(TAG, "Saved Wi-Fi credentials to NVS (SSID=%s). Rebooting...", ssid);
    httpd_resp_sendstr(req, "Wi-Fi 설정이 저장되었습니다. 약 1.5초 후 재부팅됩니다.");
    xTaskCreate(restart_task, "restart_task", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t ota_post_handler(httpd_req_t *req)
{
    if (is_captive_redirect(req)) {
        return redirect_handler(req);
    }

    s_ota_in_progress = true;

    /* Safety interlock: immediately disarm and coast motors before flash erase/write */
    if (s_pre_ota_cb) {
        s_pre_ota_cb();
    }
    vTaskDelay(pdMS_TO_TICKS(50));

    ESP_LOGI(TAG, "OTA update started (Content-Length: %d bytes)", req->content_len);
    if (req->content_len <= 0) {
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid firmware size");
        return ESP_FAIL;
    }

    const esp_partition_t *update_part = esp_ota_get_next_update_partition(NULL);
    if (!update_part) {
        ESP_LOGE(TAG, "No target OTA partition found");
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition");
        return ESP_FAIL;
    }
    if ((uint32_t)req->content_len > update_part->size) {
        ESP_LOGE(TAG, "Firmware too large (%d > %lu)", req->content_len, (unsigned long)update_part->size);
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Firmware exceeds OTA partition");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return ESP_FAIL;
    }

    char *buf = malloc(OTA_BUF_SIZE);
    if (!buf) {
        esp_ota_abort(ota_handle);
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OOM");
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    int received = 0;
    while (remaining > 0) {
        int rd = httpd_req_recv(req, buf, MIN(remaining, OTA_BUF_SIZE));
        if (rd <= 0) {
            if (rd == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            ESP_LOGE(TAG, "OTA recv error (rd=%d, received=%d)", rd, received);
            esp_ota_abort(ota_handle);
            free(buf);
            s_ota_in_progress = false;
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Socket read error");
            return ESP_FAIL;
        }

        err = esp_ota_write(ota_handle, buf, rd);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
            esp_ota_abort(ota_handle);
            free(buf);
            s_ota_in_progress = false;
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA write failed");
            return ESP_FAIL;
        }
        remaining -= rd;
        received += rd;
    }
    free(buf);

    err = esp_ota_end(ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA validation failed");
        return ESP_FAIL;
    }

    err = esp_ota_set_boot_partition(update_part);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        s_ota_in_progress = false;
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Set boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA success (%d bytes -> %s). Rebooting...", received, update_part->label);
    httpd_resp_sendstr(req, "OTA Update Successful");
    xTaskCreate(restart_task, "restart_task", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static void ws_session_close(void *arg)
{
    int fd = (int)(intptr_t)arg;
    remove_ws_client(fd);
}

static void ring_append(const char *data, size_t len)
{
    if (!data || len == 0) {
        return;
    }
    portENTER_CRITICAL(&s_log_mux);
    for (size_t i = 0; i < len; i++) {
        s_log_ring[s_log_head] = data[i];
        s_log_head = (s_log_head + 1) % LOG_RING_SIZE;
        if (s_log_count < LOG_RING_SIZE) {
            s_log_count++;
        }
    }
    portEXIT_CRITICAL(&s_log_mux);
}

static esp_err_t ws_get_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        int fd = httpd_req_to_sockfd(req);
        add_ws_client(fd);
        req->sess_ctx = (void *)(intptr_t)fd;
        req->free_ctx = ws_session_close;
        if (s_ws_conn_cb) {
            s_ws_conn_cb(fd);
        }
        BalanceWeb_SendLogHistory(fd);
        return ESP_OK;
    }

    httpd_ws_frame_t pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.type = HTTPD_WS_TYPE_TEXT;

    esp_err_t ret = httpd_ws_recv_frame(req, &pkt, 0);
    if (ret != ESP_OK) {
        return ret;
    }

    if (pkt.len > 0 && pkt.len < 2048) {
        uint8_t *buf = calloc(1, pkt.len + 1);
        if (!buf) {
            return ESP_ERR_NO_MEM;
        }
        pkt.payload = buf;
        ret = httpd_ws_recv_frame(req, &pkt, pkt.len);
        if (ret == ESP_OK && pkt.type == HTTPD_WS_TYPE_TEXT && s_ws_msg_cb) {
            buf[pkt.len] = '\0';
            s_ws_msg_cb((const char *)buf, pkt.len);
        }
        free(buf);
    }
    return ret;
}

static void dns_server_task(void *arg)
{
    (void)arg;
    char rx_buf[128];
    char tx_buf[256];
    struct sockaddr_in addr = {
        .sin_addr.s_addr = htonl(INADDR_ANY),
        .sin_family = AF_INET,
        .sin_port = htons(53),
    };

    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        s_dns_running = false;
        vTaskDelete(NULL);
        return;
    }
    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(sock);
        s_dns_running = false;
        vTaskDelete(NULL);
        return;
    }

    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    s_dns_running = true;
    ESP_LOGI(TAG, "Captive Portal DNS server started (UDP 53)");

    while (s_dns_running) {
        struct sockaddr_in src;
        socklen_t slen = sizeof(src);
        int n = recvfrom(sock, rx_buf, sizeof(rx_buf), 0, (struct sockaddr *)&src, &slen);
        if (n <= 12) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        int qlen = n - 12;
        if (qlen > (int)(sizeof(tx_buf) - 28)) {
            continue;
        }

        memcpy(tx_buf, rx_buf, 2);
        tx_buf[2] = (char)0x81;
        tx_buf[3] = (char)0x80;
        tx_buf[4] = rx_buf[4];
        tx_buf[5] = rx_buf[5];
        tx_buf[6] = 0x00;
        tx_buf[7] = 0x01;
        memset(&tx_buf[8], 0, 4);
        memcpy(&tx_buf[12], &rx_buf[12], qlen);

        int off = 12 + qlen;
        const uint8_t ans[16] = {
            0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01,
            0x00, 0x00, 0x00, 0x3C, 0x00, 0x04,
            192, 168, 4, 1
        };
        memcpy(&tx_buf[off], ans, sizeof(ans));
        sendto(sock, tx_buf, off + sizeof(ans), 0, (struct sockaddr *)&src, sizeof(src));
    }

    close(sock);
    vTaskDelete(NULL);
}

static void start_http_server(void)
{
    if (s_httpd != NULL) {
        return;
    }

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 12;
    cfg.max_open_sockets = 10;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 10;
    cfg.send_wait_timeout = 5;
    cfg.stack_size = 6144;
    cfg.uri_match_fn = httpd_uri_match_wildcard;

    if (httpd_start(&s_httpd, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed");
        return;
    }

    const httpd_uri_t uris[] = {
        { .uri = "/",         .method = HTTP_GET,  .handler = index_get_handler },
        { .uri = "/api/scan", .method = HTTP_GET,  .handler = scan_get_handler },
        { .uri = "/api/wifi", .method = HTTP_POST, .handler = wifi_post_handler },
        { .uri = "/ota",      .method = HTTP_POST, .handler = ota_post_handler },
        { .uri = "/ws",       .method = HTTP_GET,  .handler = ws_get_handler, .is_websocket = true },
        { .uri = "/*",        .method = HTTP_GET,  .handler = redirect_handler },
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_httpd, &uris[i]);
    }
    ESP_LOGI(TAG, "HTTP server started on port 80 (FW %s, IP %s)", s_app_version, s_ip_str);
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_sta_connected = false;
        if (s_retry_num < 5) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "Wi-Fi retry (%d/5)...", s_retry_num);
        } else {
            xEventGroupSetBits(s_wifi_ev, WIFI_FAIL_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&ev->ip_info.ip));
        s_retry_num = 0;
        s_sta_connected = true;
        s_dns_running = false;
        ESP_LOGI(TAG, "STA connected. IP: %s", s_ip_str);
        xEventGroupSetBits(s_wifi_ev, WIFI_CONNECTED_BIT);
    }
}

static bool init_wifi_sta(const char *ssid, const char *pass)
{
    xEventGroupClearBits(s_wifi_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);

    wifi_config_t cfg = {0};
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid) - 1);
    strncpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = (strlen(pass) == 0) ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    EventBits_t bits = xEventGroupWaitBits(s_wifi_ev,
                                           WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                           pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(15000));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

static void init_wifi_ap(void)
{
    esp_wifi_stop();
    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    esp_netif_ip_info_t ip_info = {0};
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_set_ip_info(ap_netif, &ip_info);
    esp_netif_dhcps_start(ap_netif);

    wifi_config_t cfg = {
        .ap = {
            .ssid = "ESP32_BalanceBot",
            .ssid_len = strlen("ESP32_BalanceBot"),
            .channel = 1,
            .authmode = WIFI_AUTH_OPEN,
            .max_connection = 4,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    strncpy(s_ip_str, "192.168.4.1", sizeof(s_ip_str) - 1);
    ESP_LOGI(TAG, "SoftAP ready: SSID=ESP32_BalanceBot IP=192.168.4.1");

    xTaskCreatePinnedToCore(dns_server_task, "dns_task", 4096, NULL, 5, NULL, 0);
}

static int safe_ws_vprintf(const char *fmt, va_list ap)
{
    int ret = 0;
    if (s_old_vprintf) {
        va_list ap_copy;
        va_copy(ap_copy, ap);
        ret = s_old_vprintf(fmt, ap_copy);
        va_end(ap_copy);
    }

    /* Prevent re-entrancy, ISR calls, and blocking Core 1 real-time control */
    if (!s_in_log && !xPortInIsrContext() && xPortGetCoreID() == 0) {
        s_in_log = true;
        char buf[220];
        int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
        if (n > 0) {
            if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
            buf[n] = '\0';
            ring_append(buf, (size_t)n);
            if (s_httpd != NULL && !s_ota_in_progress) {
                BalanceWeb_BroadcastText(buf, (size_t)n);
            }
        }
        s_in_log = false;
    }
    return ret;
}

void BalanceWeb_InitLogCapture(void)
{
    if (s_old_vprintf == NULL) {
        s_old_vprintf = esp_log_set_vprintf(safe_ws_vprintf);
    }
}

void BalanceWeb_Init(const char *app_version)
{
    if (app_version) {
        strncpy(s_app_version, app_version, sizeof(s_app_version) - 1);
        s_app_version[sizeof(s_app_version) - 1] = '\0';
    }

    BalanceWeb_InitLogCapture();

    s_wifi_ev = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char pass[WIFI_PASS_MAX_LEN] = {0};
    bool has_creds = false;

    nvs_handle_t h;
    if (nvs_open("storage", NVS_READONLY, &h) == ESP_OK) {
        size_t slen = sizeof(ssid);
        size_t plen = sizeof(pass);
        if (nvs_get_str(h, "wifi_ssid", ssid, &slen) == ESP_OK &&
            nvs_get_str(h, "wifi_pass", pass, &plen) == ESP_OK &&
            strlen(ssid) > 0) {
            has_creds = true;
        }
        nvs_close(h);
    }

    bool ok = has_creds ? init_wifi_sta(ssid, pass) : false;
    if (!ok) {
        init_wifi_ap();
    }

    if (s_ws_send_mtx == NULL) {
        s_ws_send_mtx = xSemaphoreCreateMutex();
    }
    start_http_server();
}

void BalanceWeb_SetWsMsgCallback(balance_web_ws_msg_cb_t cb)
{
    s_ws_msg_cb = cb;
}

void BalanceWeb_SetWsConnectCallback(balance_web_ws_connect_cb_t cb)
{
    s_ws_conn_cb = cb;
}

void BalanceWeb_SetPreOtaCallback(balance_web_pre_ota_cb_t cb)
{
    s_pre_ota_cb = cb;
}

void BalanceWeb_SendTextToClient(int fd, const char *text, size_t len)
{
    if (s_ota_in_progress || !s_httpd || fd == 0 || !text || len == 0) {
        return;
    }
    if (!s_ws_send_mtx || xSemaphoreTake(s_ws_send_mtx, pdMS_TO_TICKS(20)) != pdTRUE) {
        return;
    }
    httpd_ws_frame_t pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.payload = (uint8_t *)text;
    pkt.len = len;
    pkt.type = HTTPD_WS_TYPE_TEXT;

    if (httpd_ws_send_frame_async(s_httpd, fd, &pkt) != ESP_OK) {
        remove_ws_client(fd);
    }
    xSemaphoreGive(s_ws_send_mtx);
}

void BalanceWeb_LogText(const char *text, size_t len)
{
    if (!text || len == 0) {
        return;
    }
    ring_append(text, len);
    if (s_httpd != NULL && !s_ota_in_progress) {
        BalanceWeb_BroadcastText(text, len);
    }
}

void BalanceWeb_SendLogHistory(int fd)
{
    if (s_ota_in_progress || !s_httpd || fd == 0) {
        return;
    }
    char snapshot[LOG_RING_SIZE];
    size_t count = 0;

    portENTER_CRITICAL(&s_log_mux);
    count = s_log_count;
    if (count > 0) {
        size_t start = (s_log_head + LOG_RING_SIZE - count) % LOG_RING_SIZE;
        for (size_t i = 0; i < count; i++) {
            snapshot[i] = s_log_ring[(start + i) % LOG_RING_SIZE];
        }
    }
    portEXIT_CRITICAL(&s_log_mux);

    if (count > 0) {
        BalanceWeb_SendTextToClient(fd, snapshot, count);
    }
}

void BalanceWeb_BroadcastText(const char *text, size_t len)
{
    if (!s_httpd || !text || len == 0) {
        return;
    }
    int fds[MAX_WS_CLIENTS];
    portENTER_CRITICAL(&s_ws_mux);
    memcpy(fds, s_ws_fds, sizeof(fds));
    portEXIT_CRITICAL(&s_ws_mux);

    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (fds[i] != 0) {
            BalanceWeb_SendTextToClient(fds[i], text, len);
        }
    }
}

bool BalanceWeb_HasClients(void)
{
    bool any = false;
    portENTER_CRITICAL(&s_ws_mux);
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] != 0) {
            any = true;
            break;
        }
    }
    portEXIT_CRITICAL(&s_ws_mux);
    return any;
}

bool BalanceWeb_IsStaConnected(void)
{
    return s_sta_connected;
}

void BalanceWeb_GetIpString(char *buf, size_t buf_len)
{
    if (!buf || buf_len == 0) return;
    strncpy(buf, s_ip_str, buf_len - 1);
    buf[buf_len - 1] = '\0';
}
