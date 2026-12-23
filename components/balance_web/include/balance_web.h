#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>

typedef void (*balance_web_ws_msg_cb_t)(const char *msg, size_t len);
typedef void (*balance_web_ws_connect_cb_t)(int fd);
typedef void (*balance_web_pre_ota_cb_t)(void);

void BalanceWeb_InitLogCapture(void);
void BalanceWeb_Init(const char *app_version);
void BalanceWeb_SetWsMsgCallback(balance_web_ws_msg_cb_t cb);
void BalanceWeb_SetWsConnectCallback(balance_web_ws_connect_cb_t cb);
void BalanceWeb_SetPreOtaCallback(balance_web_pre_ota_cb_t cb);

void BalanceWeb_LogText(const char *text, size_t len);
void BalanceWeb_SendLogHistory(int fd);
void BalanceWeb_BroadcastText(const char *text, size_t len);
void BalanceWeb_SendTextToClient(int fd, const char *text, size_t len);
bool BalanceWeb_HasClients(void);
bool BalanceWeb_IsStaConnected(void);
void BalanceWeb_GetIpString(char *buf, size_t buf_len);

#ifdef __cplusplus
}
#endif
