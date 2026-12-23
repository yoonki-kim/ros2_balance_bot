idf_component_register(
    SRCS "balance_web.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server esp_wifi nvs_flash esp_event app_update lwip json
)
