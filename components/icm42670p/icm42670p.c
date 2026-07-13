#include "icm42670p.h"

#include "stdio.h"
#include <inttypes.h>
#include "math.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_timer.h"

#include "esp_system.h"
#include "esp_log.h"
#include "driver/gpio.h"


#include "i2c_master.h"
#include "inv_imu_driver.h"



#define ENABLE_ICM42670P_DEBUG      0


static const char *TAG = "ICM42670P";


static volatile int isr_count = 0; 


static int16_t  icm_accel[3];
static int16_t  icm_gyro[3];
static float    icm_accel_g[3];
static float    icm_gyro_dps[3];
static uint16_t icm_accel_fsr_g = 0;
static uint16_t icm_gyro_fsr_dps = 0;
static int      icm_start_ok = 0;

struct inv_imu_serif icm_serif;
static struct inv_imu_device icm_driver;


extern int usleep(useconds_t us);

// IMU interface for reading data
int inv_io_hal_read_reg(struct inv_imu_serif *serif, uint8_t reg, uint8_t *rbuffer, uint32_t rlen)
{
	(void)serif;

	if (rlen > UINT16_MAX - 1)
		return -1; /* Not supported */

    unsigned int retry = 0;
    while (I2C_Master_Read(ICM42670P_I2C_ADDR, reg, (uint16_t)rlen, rbuffer)) 
    {
        /* Loop in case of I2C timeout */
        usleep(32000);

        /* Timeout ~1 sec */
        retry++;
        if (retry > 32) return -1;
    }
    return 0;
}

// IMU interface for writing data
int inv_io_hal_write_reg(struct inv_imu_serif *serif, uint8_t reg, const uint8_t *wbuffer, uint32_t wlen)
{
	(void)serif;

	if (wlen > UINT16_MAX - 1)
		return -1; /* Not supported */

    unsigned int retry = 0;
    while (I2C_Master_Write(ICM42670P_I2C_ADDR, reg, (uint16_t)wlen, (uint8_t *)wbuffer)) 
    {
        /* Loop in case of I2C timeout */
        usleep(32000);

        /* Timeout ~1 sec */
        retry++;
        if (retry > 32) return -1;
    }
    return 0;

}


// Microsecond delay function
void inv_imu_sleep_us(uint32_t us)
{
	usleep(us);
}

// Get time
uint64_t inv_imu_get_time_us(void)
{
	return (uint64_t)esp_timer_get_time();
}

//////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

// IMU interrupts the GPIO callback function
static void IRAM_ATTR gpio_isr_handler(void* arg)
{
    isr_count++;
}

// Initialize the interrupt GPIO port of the icm42670p and configure the interrupt callback
static inline void Icm42670p_GPIO_Init(void)
{
    gpio_config_t io_conf = {};
    //interrupt of rising edge
    io_conf.intr_type = GPIO_INTR_ANYEDGE;
    //bit mask of the pins
    io_conf.pin_bit_mask = (1ULL<<IMU_GPIO_INT);
    //set as input mode
    io_conf.mode = GPIO_MODE_INPUT;
    //disable pull-up mode
    io_conf.pull_up_en = 0;
    io_conf.pull_down_en = 0;
    gpio_config(&io_conf);

    //install gpio isr service
    gpio_install_isr_service(0);
    //hook isr handler for specific gpio pin
    gpio_isr_handler_add(IMU_GPIO_INT, gpio_isr_handler, (void*)IMU_GPIO_INT);
}

/*
    GYRO_CONFIG register
    Gyroscope range: ±250 dps     The obtained gyroscope data divided by 131   can be converted into data with physical units, unit is: °/s
    Gyroscope range: ±500 dps     The obtained gyroscope data divided by 65.5  can be converted into data with physical units, unit is: °/s
    Gyroscope range: ±1000 dps    The obtained gyroscope data divided by 32.8  can be converted into data with physical units, unit is: °/s
    Gyroscope range: ±2000 dps    The obtained gyroscope data divided by 16.4  can be converted into data with physical units, unit is: °/s

    ACCEL_CONFIG register
    Accelerometer range: ±2g      The obtained accelerometer data divided by 16384 can be converted into data with physical units, unit is: g(m/s^2)
    Accelerometer range: ±4g      The obtained accelerometer data divided by 8192  can be converted into data with physical units, unit is: g(m/s^2)
    Accelerometer range: ±8g      The obtained accelerometer data divided by 4096  can be converted into data with physical units, unit is: g(m/s^2)
    Accelerometer range: ±16g     The obtained accelerometer data divided by 2048  can be converted into data with physical units, unit is: g(m/s^2)
*/
// Get the range of the accelerometer and gyroscope
static void get_accel_and_gyr_fsr(uint16_t *accel_fsr_g, uint16_t *gyro_fsr_dps)
{
	ACCEL_CONFIG0_FS_SEL_t accel_fsr_bitfield;
	GYRO_CONFIG0_FS_SEL_t  gyro_fsr_bitfield;

	inv_imu_get_accel_fsr(&icm_driver, &accel_fsr_bitfield);
	switch (accel_fsr_bitfield) {
	case ACCEL_CONFIG0_FS_SEL_2g:
		*accel_fsr_g = 2;
		break;
	case ACCEL_CONFIG0_FS_SEL_4g:
		*accel_fsr_g = 4;
		break;
	case ACCEL_CONFIG0_FS_SEL_8g:
		*accel_fsr_g = 8;
		break;
	case ACCEL_CONFIG0_FS_SEL_16g:
		*accel_fsr_g = 16;
		break;
	default:
		*accel_fsr_g = -1;
		break;
	}

	inv_imu_get_gyro_fsr(&icm_driver, &gyro_fsr_bitfield);
	switch (gyro_fsr_bitfield) {
	case GYRO_CONFIG0_FS_SEL_250dps:
		*gyro_fsr_dps = 250;
		break;
	case GYRO_CONFIG0_FS_SEL_500dps:
		*gyro_fsr_dps = 500;
		break;
	case GYRO_CONFIG0_FS_SEL_1000dps:
		*gyro_fsr_dps = 1000;
		break;
	case GYRO_CONFIG0_FS_SEL_2000dps:
		*gyro_fsr_dps = 2000;
		break;
	default:
		*gyro_fsr_dps = -1;
		break;
	}
}

// After the IMU has read the data, it calls back the function.
// in which the original IMU data is extracted and the units are converted according to the range.
static void imu_callback(inv_imu_sensor_event_t *event)
{
    icm_accel[0] = event->accel[0];
    icm_accel[1] = event->accel[1];
    icm_accel[2] = event->accel[2];

    icm_gyro[0] = event->gyro[0];
    icm_gyro[1] = event->gyro[1];
    icm_gyro[2] = event->gyro[2];
	
	/*
	 * Convert raw data into scaled data in (m/s^2) and (rad/s)
     * ±2g:accel*2*9.8/32767=accel/1671.84(m/s^2)
     * ±500dps:gyro*500*PI/180/32767=gyro/3754.9(rad/s)
	*/
	icm_accel_g[0]  = (float)(icm_accel[0] * icm_accel_fsr_g * 9.8) / (float)INT16_MAX;
	icm_accel_g[1]  = (float)(icm_accel[1] * icm_accel_fsr_g * 9.8) / (float)INT16_MAX;
	icm_accel_g[2]  = (float)(icm_accel[2] * icm_accel_fsr_g * 9.8) / (float)INT16_MAX;
	icm_gyro_dps[0] = (float)(icm_gyro[0] * icm_gyro_fsr_dps * M_PI) / 180 / (float)INT16_MAX;
	icm_gyro_dps[1] = (float)(icm_gyro[1] * icm_gyro_fsr_dps * M_PI) / 180 / (float)INT16_MAX;
	icm_gyro_dps[2] = (float)(icm_gyro[2] * icm_gyro_fsr_dps * M_PI) / 180 / (float)INT16_MAX;
}


// Configure IMU structure information
static int setup_mcu(struct inv_imu_serif *icm_serif)
{
	int rc = 0;

	/* Initialize serial interface between MCU and IMU */
	icm_serif->context    = 0; /* no need */
	icm_serif->read_reg   = inv_io_hal_read_reg;
	icm_serif->write_reg  = inv_io_hal_write_reg;
	icm_serif->max_read   = 1024 * 32; /* maximum number of bytes allowed per serial read */
	icm_serif->max_write  = 1024 * 32; /* maximum number of bytes allowed per serial write */
	icm_serif->serif_type = UI_I2C;    /* I2C */
	return rc;
}

// Set the IMU and check whether the chip ID meets the requirements
static int setup_imu_device(const struct inv_imu_serif *icm_serif)
{
	int     rc = 0;
	uint8_t who_am_i;

	/* Init device */
	rc = inv_imu_init(&icm_driver, icm_serif, imu_callback);
	if (rc != INV_ERROR_SUCCESS) {
		ESP_LOGE(TAG, "Failed to initialize IMU!");
		return rc;
	}

	/* Check WHOAMI */
	rc = inv_imu_get_who_am_i(&icm_driver, &who_am_i);
	if (rc != INV_ERROR_SUCCESS) {
		ESP_LOGE(TAG, "Failed to read whoami!");
		return rc;
	}

	if (who_am_i != ICM_WHOAMI) {
		ESP_LOGE(TAG, "Bad WHOAMI value!");
		ESP_LOGE(TAG, "Read 0x%02x, expected 0x%02x", who_am_i, ICM_WHOAMI);
		return INV_ERROR;
	}
    ESP_LOGI(TAG, "Read ICM_WHOAMI: 0x%02x", who_am_i);
	return rc;
}

// Configure the IMU and write related parameters
static int configure_imu_device(void)
{
	int rc = 0;
    // Low resolution mode
    rc |= inv_imu_set_accel_fsr(&icm_driver, ACCEL_CONFIG0_FS_SEL_4g);
    rc |= inv_imu_set_gyro_fsr(&icm_driver, GYRO_CONFIG0_FS_SEL_2000dps);

    // low-noise mode
    rc |= inv_imu_set_accel_frequency(&icm_driver, ACCEL_CONFIG0_ODR_400_HZ);
    rc |= inv_imu_set_gyro_frequency(&icm_driver, GYRO_CONFIG0_ODR_400_HZ);
    rc |= inv_imu_enable_accel_low_noise_mode(&icm_driver);

	rc |= inv_imu_enable_gyro_low_noise_mode(&icm_driver);

	return rc;
}

// IMU self-test function
static int run_self_test(void)
{
	inv_imu_selftest_output_t     out;
	inv_imu_selftest_parameters_t params;
	int                           rc   = INV_ERROR_SUCCESS;
	static int                    iter = 0;

	rc |= inv_imu_init_selftest_parameters_struct(&icm_driver, &params);
	/* Update `params` if needed here */

	rc |= inv_imu_run_selftest(&icm_driver, params, &out);

	if (rc != INV_ERROR_SUCCESS) 
    {
		ESP_LOGE(TAG, "[%u] An error occurred while running selftest (rc=%d)", iter, rc);
	} 
    else 
    {
		/* Print self-test status */
		ESP_LOGI(TAG, "[%u] Accel self-test %s", iter, out.accel_status == 1 ? "OK" : "KO");
		if (out.accel_status != 1) {
			ESP_LOGI(TAG, "  - Accel X: %s", out.ax_status == 1 ? "OK" : "KO");
			ESP_LOGI(TAG, "  - Accel Y: %s", out.ay_status == 1 ? "OK" : "KO");
			ESP_LOGI(TAG, "  - Accel Z: %s", out.az_status == 1 ? "OK" : "KO");
			rc |= INV_ERROR;
		}

		ESP_LOGI(TAG, "[%u] Gyro self-test %s", iter, out.gyro_status == 1 ? "OK" : "KO");
		if (out.gyro_status != 1) {
			ESP_LOGI(TAG, "  - Gyro X: %s", out.gx_status == 1 ? "OK" : "KO");
			ESP_LOGI(TAG, "  - Gyro Y: %s", out.gy_status == 1 ? "OK" : "KO");
			ESP_LOGI(TAG, "  - Gyro Z: %s", out.gz_status == 1 ? "OK" : "KO");
			rc |= INV_ERROR;
		}

		/* Check incomplete state */
		if (out.gyro_status & 0x2) {
			ESP_LOGE(TAG, "[%u] Gyro self-test are incomplete.", iter);
			rc |= INV_ERROR;
		}
	}

	iter++;
	return rc;
}


// Update IMU data
static int Icm42670p_Update_Imu_Data(void)
{
	return inv_imu_get_data_from_fifo(&icm_driver);
}


// ICM42670P Data reading task
static void Icm42670p_Task(void *arg)
{
    ESP_LOGI(TAG, "Start Icm42670p_Task with core:%d", xPortGetCoreID());
    int rc = 0;
    Icm42670p_GPIO_Init();
    setup_mcu(&icm_serif);
    rc |= setup_imu_device(&icm_serif);
    rc |= run_self_test();
    rc |= configure_imu_device();
    if (rc != INV_ERROR_SUCCESS)
    {
        icm_start_ok = -1;
        ESP_LOGI(TAG, "Delete Icm42670p_Task with core:%d", xPortGetCoreID());
        vTaskDelete(NULL);
    }
    get_accel_and_gyr_fsr(&icm_accel_fsr_g, &icm_gyro_fsr_dps);
    icm_start_ok = 1;
    ESP_LOGI(TAG, "Icm42670p Init OK");
    
    while (1)
    {
        vTaskDelay(pdMS_TO_TICKS(1));
        if (isr_count > 0)
        {
            // ESP_LOGI(TAG, "ISR Count:%d", isr_count);
            isr_count = 0;
            rc = Icm42670p_Update_Imu_Data();
            if (rc < 0)
            {
                ESP_LOGE(TAG, "Read data error:%d", rc);
            }
        }
    }

    vTaskDelete(NULL);
}

// Get the raw accelerometer data
void Icm42670p_Get_Accel_RawData(int16_t accel[3])
{
    accel[0] = icm_accel[0];
    accel[1] = icm_accel[1];
    accel[2] = icm_accel[2];
}

// Get the raw data of the gyroscope
void Icm42670p_Get_Gyro_RawData(int16_t gyro[3])
{
    gyro[0] = icm_gyro[0];
    gyro[1] = icm_gyro[1];
    gyro[2] = icm_gyro[2];
}

// Get the accelerometer scaled data
void Icm42670p_Get_Accel_g(float accel_g[3])
{
    accel_g[0] = icm_accel_g[0];
    accel_g[1] = icm_accel_g[1];
    accel_g[2] = icm_accel_g[2];
}

// Get the zoom data of the gyroscope
void Icm42670p_Get_Gyro_dps(float gyro_dps[3])
{
    gyro_dps[0] = icm_gyro_dps[0];
    gyro_dps[1] = icm_gyro_dps[1];
    gyro_dps[2] = icm_gyro_dps[2];
}

// Returns 1 when IMU initializing successfully, returns -1 when failed, and returns 0 when initializing
int Icm42670p_Start_OK(void)
{
    return icm_start_ok;
}

// Get the acceleration and gyroscope FSR
void Icm42670p_Get_Accel_Gyro_FSR(uint16_t *accel_fsr_g, uint16_t *gyro_fsr_dps)
{
    *accel_fsr_g = icm_accel_fsr_g;
    *gyro_fsr_dps = icm_gyro_fsr_dps;
}

// Initialize ICM42670P
void Icm42670p_Init(void)
{
    // Initialize the I2C interface
    I2C_Master_Init();
    // Start an IMU task
    xTaskCreatePinnedToCore(Icm42670p_Task, "Icm42670p_Task", 5*1024, NULL, 5, NULL, 1);
}



