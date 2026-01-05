#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>

#include <esp_log.h>
#include <esp_system.h>
#include <sys/socket.h>
#include <esp_timer.h>

#include "cyborg_who_camera.h"
#include "img_converters.h"
#include "shared_resources.h"

#include <string.h> // For memcpy
#include <stdint.h> // For int16_t, int64_t

static const char *TAG = "CAMERA_TASK";
// static const int CAMERA_REPORT_RATE_HZ = 20;
// static const int CAMERA_REPORT_RATE_MS = 1000 / CAMERA_REPORT_RATE_HZ;

SemaphoreHandle_t cam_smf;
TimerHandle_t cam_timer;

// void cam_isr(TimerHandle_t xTimer) {
// 	int aux = 0;
// 	xSemaphoreGiveFromISR(cam_smf, &aux);

// 	if (aux) {
// 		portYIELD_FROM_ISR();
// 	}
// }

static void camera_runtask(void *pvParameters)
{
    ESP_LOGI(TAG, "Started RGB camera task (queue-driven)!");

    QueueHandle_t queue_ptr = NULL;
    SemaphoreHandle_t smf_ptr = NULL;

    if (BYPASS_AUTONAV == 1 || CAMERA_PIXFORMAT == PIXFORMAT_JPEG) {
        ESP_LOGI(TAG, "Configured queue and semaphores to bypass autonavigation.");
        queue_ptr = send_cam_queue;
        smf_ptr = send_smf; // Use the send semaphore for JPEG frames
    } else {
        ESP_LOGI(TAG, "Configured queue and semaphores for autonavigation.");
        queue_ptr = autonav_proc_queue;
        smf_ptr = proc_smf; // Use the send semaphore for non-JPEG frames
    }

    while (true)
    {
        // Only proceed if there's space in the queue
        if (uxQueueSpacesAvailable(queue_ptr) > 0)
        {
            camera_fb_t *frame = esp_camera_fb_get();
            if (frame) {
                if (xQueueSend(queue_ptr, &frame, 0) == pdPASS) {
                    // ESP_LOGI(TAG, "Captured frame, enqueued.");
                    xSemaphoreGive(smf_ptr);
                    if (BYPASS_AUTONAV == 1 || CAMERA_PIXFORMAT == PIXFORMAT_JPEG) {
                        send_cam_trigger = true;
                    }
                } else {
                    ESP_LOGE(TAG, "Queue space was reported, but enqueue failed.");
                    esp_camera_fb_return(frame);
                }
            }
        }

        // Optional: avoid busy looping too tightly
        vTaskDelay(pdMS_TO_TICKS(1)); // Reduce CPU usage
    }
}


void camera_createtask(void){        
    cam_smf = xSemaphoreCreateBinary();
    BaseType_t result = xTaskCreatePinnedToCore(camera_runtask, TAG, 4 * 1024, NULL, 3, NULL, 1);
    
    // Check if the task was created successfully
    if (result == pdPASS) {
        ESP_LOGI(TAG, "Started CAMERA task!");
    } else {
        ESP_LOGE(TAG, "Failed to start CAMERA task.");
    }
}

void camera_init(const pixformat_t pixel_fromat,
                     const framesize_t frame_size,
                     const uint8_t fb_count)
{
    ESP_LOGI(TAG, "Camera module is %s", CAMERA_MODULE_NAME);

#if CONFIG_CAMERA_MODULE_ESP_EYE || CONFIG_CAMERA_MODULE_ESP32_CAM_BOARD
    /* IO13, IO14 is designed for JTAG by default,
     * to use it as generalized input,
     * firstly declair it as pullup input */
    gpio_config_t conf;
    conf.mode = GPIO_MODE_INPUT;
    conf.pull_up_en = GPIO_PULLUP_ENABLE;
    conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    conf.intr_type = GPIO_INTR_DISABLE;
    conf.pin_bit_mask = 1LL << 13;
    gpio_config(&conf);
    conf.pin_bit_mask = 1LL << 14;
    gpio_config(&conf);
#endif

    camera_config_t config;
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = CAMERA_PIN_D0;
    config.pin_d1 = CAMERA_PIN_D1;
    config.pin_d2 = CAMERA_PIN_D2;
    config.pin_d3 = CAMERA_PIN_D3;
    config.pin_d4 = CAMERA_PIN_D4;
    config.pin_d5 = CAMERA_PIN_D5;
    config.pin_d6 = CAMERA_PIN_D6;
    config.pin_d7 = CAMERA_PIN_D7;
    config.pin_xclk = CAMERA_PIN_XCLK;
    config.pin_pclk = CAMERA_PIN_PCLK;
    config.pin_vsync = CAMERA_PIN_VSYNC;
    config.pin_href = CAMERA_PIN_HREF;
    config.pin_sccb_sda = CAMERA_PIN_SIOD;
    config.pin_sccb_scl = CAMERA_PIN_SIOC;
    config.pin_pwdn = CAMERA_PIN_PWDN;
    config.pin_reset = CAMERA_PIN_RESET;
    config.xclk_freq_hz = XCLK_FREQ_HZ;
    config.pixel_format = pixel_fromat;
    config.frame_size = frame_size;
    config.jpeg_quality = 12;
    config.fb_count = fb_count;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;

    // camera init
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Camera init failed with error 0x%x", err);
        return;
    }

    ESP_LOGI(TAG, "Initialized camera");
}


