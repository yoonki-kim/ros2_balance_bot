idf_component_register(
    SRCS "balance_imu.c"
    INCLUDE_DIRS "include"
    REQUIRES inv_imu i2c_master esp_timer driver
)
