idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES balance_ctrl balance_web balance_imu balance_motor flash key nvs_flash app_update driver json
)
