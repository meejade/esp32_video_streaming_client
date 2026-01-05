/* i2c - Simple example

   Simple I2C example that shows how to initialize I2C
   as well as reading and writing from and to registers for a sensor connected over I2C.

   The sensor used in this example is a MPU9250 inertial measurement unit.

   For other examples please check:
   https://github.com/espressif/esp-idf/tree/master/examples

   See README.md file to get detailed usage of this example.

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "esp_log.h"
#include "ets_sys.h"
#include <driver/i2c_master.h>
#include "imu_driver.h"

static const char *TAGI = "i2c-simple-example";
static i2c_master_bus_handle_t bus_handle;
static i2c_master_dev_handle_t dev_handle;


#define I2C_MASTER_SCL_IO           CONFIG_I2C_MASTER_SCL      /*!< GPIO number used for I2C master clock */
#define I2C_MASTER_SDA_IO           CONFIG_I2C_MASTER_SDA      /*!< GPIO number used for I2C master data  */
#define I2C_MASTER_NUM              0                          /*!< I2C master i2c port number, the number of i2c peripheral interfaces available will depend on the chip */
#define I2C_MASTER_FREQ_HZ          400000                     /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE   0                          /*!< I2C master doesn't need buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0                          /*!< I2C master doesn't need buffer */
#define I2C_MASTER_TIMEOUT_MS       1000

#define MPU9250_SENSOR_ADDR                 0x68        /*!< Slave address of the MPU9250 sensor */
#define MPU9250_WHO_AM_I_REG_ADDR           0x75        /*!< Register addresses of the "who am I" register */
#define testReg           0x74        /*!< Register addresses of the "who am I" register */

#define MPU9250_PWR_MGMT_1_REG_ADDR         0x6B        /*!< Register addresses of the power managment register */
#define MPU9250_RESET_BIT                   7

#define IAM20680_accX_H     0x3B
#define IAM20680_accX_L     0x3C
#define IAM20680_accY_H     0x3D
#define IAM20680_accY_L     0x3E
#define IAM20680_accZ_H     0x3F
#define IAM20680_accZ_L     0x40
#define IAM20680_gyrX_H     0x43
#define IAM20680_gyrX_L     0x44
#define IAM20680_gyrY_H     0x45
#define IAM20680_gyrY_L     0x46
#define IAM20680_gyrZ_H     0x47
#define IAM20680_gyrZ_L     0x48

/**
 * @brief Read a sequence of bytes from a MPU9250 sensor registers
 */
static esp_err_t mpu9250_register_read(uint8_t reg_addr, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(dev_handle, (uint8_t *)&reg_addr, 1, data, len, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS);
}

/**
 * @brief Write a byte to a MPU9250 sensor register
 */
// static esp_err_t mpu9250_register_write_byte(uint8_t reg_addr, uint8_t *data, size_t len)
// {

//     i2c_device_config_t dev_cfg = {
//         .dev_addr_length = I2C_ADDR_BIT_LEN_7,
//         .device_address = reg_addr,
//         .scl_speed_hz = I2C_MASTER_FREQ_HZ,
//     };

//     i2c_master_dev_handle_t dev_handle;
//     ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle));

//     return i2c_master_transmit(dev_handle, data, len, I2C_MASTER_TIMEOUT_MS / portTICK_PERIOD_MS); 
// }

/**
 * @brief i2c master initialization
 */
static void i2c_master_init(void)
{
    i2c_master_bus_config_t i2c_mst_config = {
        .clk_source =  I2C_CLK_SRC_DEFAULT,
        .i2c_port = I2C_MASTER_NUM,
        .scl_io_num = I2C_MASTER_SCL_IO,
        .sda_io_num = I2C_MASTER_SDA_IO,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };

    ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_mst_config, &bus_handle));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = MPU9250_SENSOR_ADDR,
        .scl_speed_hz = 100000,
    };

    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_handle, &dev_cfg, &dev_handle));
}
void read_imu_data(int16_t *out_data){
    uint8_t data[14];
    // Read all registers in one transaction starting from accX_H
    esp_err_t ret = mpu9250_register_read(IAM20680_accX_H, data, 14);
    if (ret != ESP_OK) {
        ESP_LOGE(TAGI, "Failed to read IMU data");
        return;
    }

    // Convert data to 16-bit values
    for (int i = 0; i < 7; i++) {
        out_data[i] = (data[i*2] << 8) | data[i*2+1];
    }
}

void imu_init(void){
    i2c_master_init();
    ESP_LOGI(TAGI, "I2C initialized successfully");
}
