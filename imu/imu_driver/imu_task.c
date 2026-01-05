#include <string.h> // For memcpy
#include <stdint.h> // For int16_t, int64_t
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_log.h>
#include "imu_driver.h"

// Customized
#include "shared_resources.h"

static const char *TAG = "IMU_TASK";
static const int IMU_REPORT_RATE_HZ = 100;
static const int IMU_REPORT_RATE_MS = 1000 / IMU_REPORT_RATE_HZ;


SemaphoreHandle_t imu_smf;
TimerHandle_t imu_timer;

void imu_isr(TimerHandle_t xTimer) {
	int aux = 0;
	xSemaphoreGiveFromISR(imu_smf, &aux);

	if (aux) {
		portYIELD_FROM_ISR();
	}
}

static void imu_runtask(void *pvParameters)
{

	imu_smf = xSemaphoreCreateBinary();
	imu_timer = xTimerCreate("timer_smf", pdMS_TO_TICKS(IMU_REPORT_RATE_MS), true, 0, &imu_isr);

	int16_t imu_data[7];
	xTimerStart(imu_timer, 0);
    
    ESP_LOGI(TAG, "Started IMU task successfully!");

    while (true)
    {
    	xSemaphoreTake(imu_smf, portMAX_DELAY);

        // ESP_LOGI(TAG, "Capturing IMU data...");
        
        read_imu_data(imu_data);
        // ESP_LOGI(TAG, "IMU data captured: %d %d %d %d %d %d", imu_data[0], imu_data[1], imu_data[2], imu_data[3], imu_data[4], imu_data[5], imu_data[6]);

        if (xQueueSend(send_imu_queue, imu_data, portMAX_DELAY) == pdPASS) {
            send_imu_trigger = true;
            xSemaphoreGive(send_smf);
        } else {
            ESP_LOGE(TAG, "Frame queue full, failed to enqueue frame.");
        }

    }
}

void imu_createtask(void){    
    BaseType_t result = xTaskCreate(imu_runtask, TAG, 4 * 1024, NULL, 4, NULL);

    // Check if the task was created successfully
    if (result == pdPASS) {
        ESP_LOGI(TAG, "Started IMU task!");
    } else {
        ESP_LOGE(TAG, "Failed to start IMU task.");
    }
}

