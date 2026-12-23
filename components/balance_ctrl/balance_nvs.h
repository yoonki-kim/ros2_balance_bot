#pragma once

#include "esp_err.h"
#include "balance_ctrl.h"

esp_err_t BalanceNvs_LoadParams(balance_params_t *out);
esp_err_t BalanceNvs_SaveParams(const balance_params_t *in);
esp_err_t BalanceNvs_EraseParams(void);
