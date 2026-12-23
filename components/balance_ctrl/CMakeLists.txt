idf_component_register(
    SRCS "balance_ctrl.c" "balance_nvs.c"
    INCLUDE_DIRS "include"
    REQUIRES balance_imu balance_motor nvs_flash esp_timer driver
)
