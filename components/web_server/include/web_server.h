#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <stddef.h>

/**
 * @brief Initialize Wi-Fi (SoftAP/Station with Captive Portal), 
 *        DNS Redirect Server, HTTP/Websocket Server, and OTA endpoints.
 *        This function should be called on Core 0.
 */
void web_server_init(void);

/**
 * @brief Broadcast log strings to all connected WebSocket clients.
 * 
 * @param log_str The log message to broadcast.
 * @param len Length of the log message.
 */
void web_server_send_log(const char* log_str, size_t len);

/**
 * @brief Callback function type for processing CLI commands received via WebSocket.
 */
typedef void (*web_server_cli_callback_t)(const char* cmd_line);

/**
 * @brief Register callback to handle incoming CLI commands from WebSocket.
 * 
 * @param callback Function pointer to CLI handler.
 */
void web_server_set_cli_callback(web_server_cli_callback_t callback);

#endif /* WEB_SERVER_H */
