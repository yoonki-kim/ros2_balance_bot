#include "web_server.h"
#include "index_html.h"

#include <stdio.h>
#include <string.h>
#include <sys/param.h>
#include <sys/unistd.h>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_ota_ops.h"
#include "esp_http_server.h"
#include "esp_netif.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#define WIFI_SSID_MAX_LEN 32
#define WIFI_PASS_MAX_LEN 64
#define MAX_WS_CLIENTS 8

static const char *TAG = "WEB_SERVER";

// Wi-Fi Connection Event Group
static EventGroupHandle_t s_wifi_event_group;
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
static int s_retry_num = 0;

static httpd_handle_t s_web_server = NULL;
static int s_ws_fds[MAX_WS_CLIENTS] = {0};
static web_server_cli_callback_t g_cli_callback = NULL;

// DNS Redirect Server Task Handle
static TaskHandle_t s_dns_task_handle = NULL;
static bool s_dns_server_running = false;

// Register WebSocket client file descriptor
static void add_ws_client(int fd)
{
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] == 0) {
            s_ws_fds[i] = fd;
            ESP_LOGI(TAG, "Added WS client fd: %d", fd);
            return;
        }
    }
}

// Remove WebSocket client file descriptor
static void remove_ws_client(int fd)
{
    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] == fd) {
            s_ws_fds[i] = 0;
            ESP_LOGI(TAG, "Removed WS client fd: %d", fd);
            return;
        }
    }
}

static bool is_captive_portal(httpd_req_t *req)
{
    // SoftAP(Captive Portal) 모드가 아닐 경우 리다이렉트 로직 우회
    if (!s_dns_server_running) {
        return false;
    }

    // API 엔드포인트는 리다이렉트 대상에서 예외 처리
    if (strncmp(req->uri, "/api/", 5) == 0 || strncmp(req->uri, "/ota", 4) == 0 || strncmp(req->uri, "/ws", 3) == 0) {
        return false;
    }

    char host[128];
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK) {
        if (strstr(host, "192.168.4.1") != NULL) {
            return false;
        }
    }
    return true;
}

// Captive Portal Redirect Handler
static esp_err_t redirect_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "Redirecting non-portal request: %s", req->uri);
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

// GET / Handler
static esp_err_t index_get_handler(httpd_req_t *req)
{
    if (is_captive_portal(req)) {
        return redirect_handler(req);
    }
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, index_html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// GET /api/scan Handler
static esp_err_t scan_get_handler(httpd_req_t *req)
{
    if (is_captive_portal(req)) {
        return redirect_handler(req);
    }

    wifi_scan_config_t scan_config = {
        .ssid = NULL,
        .bssid = NULL,
        .channel = 0,
        .show_hidden = true
    };

    esp_wifi_scan_start(&scan_config, true);

    uint16_t ap_count = 0;
    esp_wifi_scan_get_ap_num(&ap_count);
    if (ap_count > 16) ap_count = 16; // Limit to 16 APs

    wifi_ap_record_t *ap_records = malloc(sizeof(wifi_ap_record_t) * ap_count);
    if (ap_records == NULL) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory allocation failed");
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&ap_count, ap_records));

    // Construct simple JSON response
    char *json_buf = malloc(2048);
    if (json_buf == NULL) {
        free(ap_records);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory allocation failed");
        return ESP_FAIL;
    }

    int len = sprintf(json_buf, "[");
    for (int i = 0; i < ap_count; i++) {
        len += sprintf(json_buf + len, "{\"ssid\":\"%s\",\"rssi\":%d}%s",
                       (char*)ap_records[i].ssid, ap_records[i].rssi,
                       (i == ap_count - 1) ? "" : ",");
    }
    sprintf(json_buf + len, "]");

    free(ap_records);

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, json_buf);
    free(json_buf);

    return ESP_OK;
}

// Restart Task
static void restart_timer_callback(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
}

// POST /api/wifi Handler
static esp_err_t wifi_post_handler(httpd_req_t *req)
{
    ESP_LOGI(TAG, "===============================================");
    ESP_LOGI(TAG, "[API] POST /api/wifi endpoint called!");
    ESP_LOGI(TAG, "===============================================");

    if (is_captive_portal(req)) {
        ESP_LOGW(TAG, "[API] Blocked by Captive Portal Check! (Redirecting)");
        return redirect_handler(req);
    }

    char content[256];
    int ret = httpd_req_recv(req, content, MIN(req->content_len, sizeof(content) - 1));
    if (ret <= 0) {
        ESP_LOGE(TAG, "[API] Failed to receive POST content! (ret=%d)", ret);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Failed to receive post content");
        return ESP_FAIL;
    }
    content[ret] = '\0';
    ESP_LOGI(TAG, "[API] Raw Received Payload: %s", content);

    // Simple JSON parsing for ssid and pass
    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char pass[WIFI_PASS_MAX_LEN] = {0};
    
    char *ssid_ptr = strstr(content, "\"ssid\"");
    char *pass_ptr = strstr(content, "\"pass\"");

    if (ssid_ptr) {
        ssid_ptr = strchr(ssid_ptr + 6, '"');
        if (ssid_ptr) {
            ssid_ptr++;
            char *end = strchr(ssid_ptr, '"');
            if (end) strncpy(ssid, ssid_ptr, MIN(end - ssid_ptr, sizeof(ssid) - 1));
        }
    }
    if (pass_ptr) {
        pass_ptr = strchr(pass_ptr + 6, '"');
        if (pass_ptr) {
            pass_ptr++;
            char *end = strchr(pass_ptr, '"');
            if (end) strncpy(pass, pass_ptr, MIN(end - pass_ptr, sizeof(pass) - 1));
        }
    }

    ESP_LOGI(TAG, "[API] Parsed SSID: '%s', Password: '%s'", ssid, pass);

    if (strlen(ssid) == 0) {
        ESP_LOGE(TAG, "[API] Error: SSID string is empty");
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID is required");
        return ESP_FAIL;
    }

    // Save to NVS
    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &my_handle);
    if (err == ESP_OK) {
        nvs_set_str(my_handle, "wifi_ssid", ssid);
        nvs_set_str(my_handle, "wifi_pass", pass);
        nvs_commit(my_handle);
        nvs_close(my_handle);
        ESP_LOGI(TAG, "Saved new WiFi credentials to NVS: SSID=[%s]", ssid);
    } else {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "NVS Open Failed");
        return ESP_FAIL;
    }

    httpd_resp_sendstr(req, "WiFi 설정이 성공적으로 저장되었습니다. 2초 뒤 시스템이 재부팅됩니다.");

    // Create a temporary task to restart the ESP32
    xTaskCreate(restart_timer_callback, "restart_task", 2048, NULL, 5, NULL);

    return ESP_OK;
}

// POST /ota Handler (Direct Binary Stream)
static esp_err_t ota_post_handler(httpd_req_t *req)
{
    if (is_captive_portal(req)) {
        return redirect_handler(req);
    }

    ESP_LOGI(TAG, "OTA Update Started. Content-Length: %d", req->content_len);

    const esp_partition_t *update_partition = esp_ota_get_next_update_partition(NULL);
    if (update_partition == NULL) {
        ESP_LOGE(TAG, "No OTA partition found");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition found");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_partition, OTA_SIZE_UNKNOWN, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA initialization failed");
        return ESP_FAIL;
    }

    char *buf = malloc(1024);
    if (buf == NULL) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Memory allocation failed");
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    int received = 0;

    while (remaining > 0) {
        int read_bytes = httpd_req_recv(req, buf, MIN(remaining, 1024));
        if (read_bytes <= 0) {
            if (read_bytes == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            ESP_LOGE(TAG, "Socket read error");
            esp_ota_end(ota_handle);
            free(buf);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Socket read error");
            return ESP_FAIL;
        }

        err = esp_ota_write(ota_handle, (const void *)buf, read_bytes);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
            esp_ota_end(ota_handle);
            free(buf);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA write failed");
            return ESP_FAIL;
        }

        remaining -= read_bytes;
        received += read_bytes;
    }

    free(buf);

    err = esp_ota_end(ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA end validation failed");
        return ESP_FAIL;
    }

    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to set boot partition");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA Successful. Rebooting in 2 seconds...");
    httpd_resp_sendstr(req, "OTA Update Successful. Rebooting...");

    xTaskCreate(restart_timer_callback, "restart_task", 2048, NULL, 5, NULL);
    return ESP_OK;
}

// WebSocket Session Close Callback
static void ws_session_close(void *arg)
{
    int fd = (int)arg;
    remove_ws_client(fd);
}

// GET /ws Handler
static esp_err_t ws_get_handler(httpd_req_t *req)
{
    if (req->method == HTTP_GET) {
        ESP_LOGI(TAG, "Handshake done, new WS client connection");
        int fd = httpd_req_to_sockfd(req);
        add_ws_client(fd);
        req->sess_ctx = (void *)fd;
        req->free_ctx = ws_session_close;
        return ESP_OK;
    }

    httpd_ws_frame_t ws_pkt;
    uint8_t *buf = NULL;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    /* Get payload length */
    esp_err_t ret = httpd_ws_recv_frame(req, &ws_pkt, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "httpd_ws_recv_frame failed to get frame len: %d", ret);
        return ret;
    }

    if (ws_pkt.len > 0) {
        buf = calloc(1, ws_pkt.len + 1);
        if (buf == NULL) {
            ESP_LOGE(TAG, "Failed to allocate memory for WS frame payload");
            return ESP_ERR_NO_MEM;
        }
        ws_pkt.payload = buf;
        ret = httpd_ws_recv_frame(req, &ws_pkt, ws_pkt.len);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "httpd_ws_recv_frame failed: %d", ret);
            free(buf);
            return ret;
        }

        // Process incoming command
        if (ws_pkt.type == HTTPD_WS_TYPE_TEXT) {
            buf[ws_pkt.len] = '\0';
            ESP_LOGI(TAG, "Received CLI command from WS: %s", (char *)buf);
            if (g_cli_callback) {
                g_cli_callback((char *)buf);
            }
        }
        free(buf);
    }
    return ESP_OK;
}

// DNS Server (UDP Port 53) - Simple redirection to 192.168.4.1
static void dns_server_task(void *pvParameters)
{
    char rx_buffer[128];
    char tx_buffer[256];
    struct sockaddr_in dest_addr;
    dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(53);

    int listen_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "Unable to create DNS socket: errno %d", errno);
        s_dns_server_running = false;
        vTaskDelete(NULL);
        return;
    }

    int err = bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err < 0) {
        ESP_LOGE(TAG, "DNS socket unable to bind: errno %d", errno);
        close(listen_sock);
        s_dns_server_running = false;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "DNS Redirect Server started on Port 53");
    s_dns_server_running = true;

    while (s_dns_server_running) {
        struct sockaddr_in source_addr;
        socklen_t socklen = sizeof(source_addr);
        int len = recvfrom(listen_sock, rx_buffer, sizeof(rx_buffer), 0, (struct sockaddr *)&source_addr, &socklen);
        
        if (len < 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        if (len > 12) {
            // DNS header response generation
            memcpy(tx_buffer, rx_buffer, 2); // Copy transaction ID
            tx_buffer[2] = 0x81; // Response flags (standard query response, no error)
            tx_buffer[3] = 0x80;
            tx_buffer[4] = rx_buffer[4]; // Copy Question count
            tx_buffer[5] = rx_buffer[5];
            tx_buffer[6] = 0x00; // Answer RRs count = 1
            tx_buffer[7] = 0x01;
            memset(&tx_buffer[8], 0, 4); // Authority / Additional count = 0

            // Copy Query Section
            int query_len = len - 12;
            memcpy(&tx_buffer[12], &rx_buffer[12], query_len);

            int offset = 12 + query_len;

            // Answers Section: A Record mapping to 192.168.4.1
            tx_buffer[offset++] = 0xc0; // Name pointer to offset 12
            tx_buffer[offset++] = 0x0c;
            tx_buffer[offset++] = 0x00; // Type A
            tx_buffer[offset++] = 0x01;
            tx_buffer[offset++] = 0x00; // Class IN
            tx_buffer[offset++] = 0x01;
            tx_buffer[offset++] = 0x00; // TTL: 60s
            tx_buffer[offset++] = 0x00;
            tx_buffer[offset++] = 0x00;
            tx_buffer[offset++] = 0x3c;
            tx_buffer[offset++] = 0x00; // Data Length: 4 bytes
            tx_buffer[offset++] = 0x04;
            tx_buffer[offset++] = 192;  // IP: 192.168.4.1
            tx_buffer[offset++] = 168;
            tx_buffer[offset++] = 4;
            tx_buffer[offset++] = 1;

            sendto(listen_sock, tx_buffer, offset, 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
        }
    }

    close(listen_sock);
    vTaskDelete(NULL);
}

// Start HTTP Server
static void start_web_server(void)
{
    if (s_web_server != NULL) return;

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 12;
    config.max_open_sockets = 13;          // 소켓 동시 접속 허용량 상향
    config.lru_purge_enable = true;        // 꽉 찼을 경우 LRU 기반 오래된 소켓 강제 회수
    config.recv_wait_timeout = 5;          // 끊긴 소켓을 빠르게 반환하기 위한 수신 타임아웃
    config.send_wait_timeout = 5;          // 송신 타임아웃 단축
    // Captive portal needs wildcard handling
    config.uri_match_fn = httpd_uri_match_wildcard;

    ESP_LOGI(TAG, "Starting HTTP Server on Port 80");
    if (httpd_start(&s_web_server, &config) == ESP_OK) {
        // Register HTTP Endpoints
        httpd_uri_t index_uri = { .uri = "/", .method = HTTP_GET, .handler = index_get_handler, .user_ctx = NULL };
        httpd_register_uri_handler(s_web_server, &index_uri);

        httpd_uri_t scan_uri = { .uri = "/api/scan", .method = HTTP_GET, .handler = scan_get_handler, .user_ctx = NULL };
        httpd_register_uri_handler(s_web_server, &scan_uri);

        httpd_uri_t wifi_uri = { .uri = "/api/wifi", .method = HTTP_POST, .handler = wifi_post_handler, .user_ctx = NULL };
        httpd_register_uri_handler(s_web_server, &wifi_uri);

        httpd_uri_t ota_uri = { .uri = "/ota", .method = HTTP_POST, .handler = ota_post_handler, .user_ctx = NULL };
        httpd_register_uri_handler(s_web_server, &ota_uri);

        httpd_uri_t ws_uri = { .uri = "/ws", .method = HTTP_GET, .handler = ws_get_handler, .user_ctx = NULL, .is_websocket = true };
        httpd_register_uri_handler(s_web_server, &ws_uri);

        // Wildcard fallback for Captive Portal redirects
        httpd_uri_t redirect_uri = { .uri = "/*", .method = HTTP_GET, .handler = redirect_handler, .user_ctx = NULL };
        httpd_register_uri_handler(s_web_server, &redirect_uri);
    }
}

// Wi-Fi Event Handler
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                                int32_t event_id, void* event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_retry_num < 5) {
            esp_wifi_connect();
            s_retry_num++;
            ESP_LOGI(TAG, "Retry connection to AP (%d/5)...", s_retry_num);
        } else {
            xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI(TAG, "Got IP address: " IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

// Initialize Wi-Fi in Station mode
static bool init_wifi_sta(const char* ssid, const char* pass)
{
    // Clear any previous connection event bits before starting a new connection
    xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT);

    wifi_config_t wifi_config = {0};
    strncpy((char*)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char*)wifi_config.sta.password, pass, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Connecting to AP: %s...", ssid);

    /* Waiting until either the connection is established (WIFI_CONNECTED_BIT) or connection failed for the maximum
     * number of re-tries (WIFI_FAIL_BIT). The bits are set by event_handler (see above) */
    EventBits_t bits = xEventGroupWaitBits(s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
            pdFALSE,
            pdFALSE,
            pdMS_TO_TICKS(10000)); // Wait up to 10 seconds

    bool connected = false;
    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Connected to SSID:%s", ssid);
        connected = true;
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGI(TAG, "Failed to connect to SSID:%s", ssid);
    } else {
        ESP_LOGE(TAG, "WiFi connection timeout");
    }

    return connected;
}

// Initialize Wi-Fi in SoftAP mode (For Captive Portal)
static void init_wifi_ap(void)
{
    ESP_LOGI(TAG, "Starting SoftAP Mode...");
    ESP_ERROR_CHECK(esp_wifi_stop());

    esp_netif_t *ap_netif = esp_netif_create_default_wifi_ap();
    
    // Set static IP for Captive Portal (192.168.4.1)
    esp_netif_ip_info_t ip_info;
    memset(&ip_info, 0, sizeof(esp_netif_ip_info_t));
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
    esp_netif_dhcps_stop(ap_netif);
    esp_netif_set_ip_info(ap_netif, &ip_info);
    esp_netif_dhcps_start(ap_netif);

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "ESP32_BalanceBot",
            .ssid_len = strlen("ESP32_BalanceBot"),
            .channel = 1,
            .authmode = WIFI_AUTH_OPEN,
            .max_connection = 4,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP Running. SSID: ESP32_BalanceBot | IP: 192.168.4.1");

    // Start DNS Redirect server task on Core 0
    xTaskCreatePinnedToCore(dns_server_task, "dns_server_task", 4096, NULL, 5, &s_dns_task_handle, 0);
}

// Initialization Entrypoint (Core 0)
static vprintf_like_t s_old_vprintf = NULL;

static int custom_vprintf(const char *fmt, va_list ap)
{
    int ret = 0;
    if (s_old_vprintf) {
        ret = s_old_vprintf(fmt, ap);
    }

    char buf[256];
    int len = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    if (len > 0) {
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        buf[len] = '\0';
        web_server_send_log(buf, len);
    }
    return ret;
}

void web_server_init(void)
{
    if (s_old_vprintf == NULL) {
        s_old_vprintf = esp_log_set_vprintf(custom_vprintf);
    }
    ESP_LOGI(TAG, "Initializing Web Server Subsystem on Core 0...");

    // Create Wi-Fi event group early to avoid null pointer crashes on async events
    s_wifi_event_group = xEventGroupCreate();

    // Initialize Network Interface Stack
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t instance_any_id;
    esp_event_handler_instance_t instance_got_ip;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_any_id));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        &instance_got_ip));

    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));

    // Try to read WiFi configuration from NVS
    char ssid[WIFI_SSID_MAX_LEN] = {0};
    char pass[WIFI_PASS_MAX_LEN] = {0};

    nvs_handle_t my_handle;
    esp_err_t err = nvs_open("storage", NVS_READONLY, &my_handle);
    bool has_creds = false;
    if (err == ESP_OK) {
        size_t ssid_len = sizeof(ssid);
        size_t pass_len = sizeof(pass);
        if (nvs_get_str(my_handle, "wifi_ssid", ssid, &ssid_len) == ESP_OK &&
            nvs_get_str(my_handle, "wifi_pass", pass, &pass_len) == ESP_OK) {
            has_creds = true;
        }
        nvs_close(my_handle);
    }

    bool wifi_sta_connected = false;
    if (has_creds && strlen(ssid) > 0) {
        wifi_sta_connected = init_wifi_sta(ssid, pass);
    }

    if (!wifi_sta_connected) {
        // Fallback to SoftAP mode for Captive Portal provisioning
        init_wifi_ap();
    } else {
        ESP_LOGI(TAG, "System running in WiFi Station Mode (IP allocated)");
    }

    // Start Web server
    start_web_server();
}

// Websocket Log Broadcaster
void web_server_send_log(const char* log_str, size_t len)
{
    if (s_web_server == NULL) return;

    httpd_ws_frame_t ws_pkt;
    memset(&ws_pkt, 0, sizeof(httpd_ws_frame_t));
    ws_pkt.payload = (uint8_t*)log_str;
    ws_pkt.len = len;
    ws_pkt.type = HTTPD_WS_TYPE_TEXT;

    for (int i = 0; i < MAX_WS_CLIENTS; i++) {
        if (s_ws_fds[i] != 0) {
            esp_err_t ret = httpd_ws_send_frame_async(s_web_server, s_ws_fds[i], &ws_pkt);
            if (ret != ESP_OK) {
                ESP_LOGW(TAG, "Failed to send WS log to fd %d: %s", s_ws_fds[i], esp_err_to_name(ret));
                // Connection might be dead
                remove_ws_client(s_ws_fds[i]);
            }
        }
    }
}

// Register CLI command handler
void web_server_set_cli_callback(web_server_cli_callback_t callback)
{
    g_cli_callback = callback;
}
