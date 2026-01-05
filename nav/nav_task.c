#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <freertos/queue.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

#include <esp_camera.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

#include "shared_resources.h"
#include "dac_driver.h"

static const char *TAG = "NAV_TASK";
static const char *JPEG_TAG = "JPEG_TASK";
static uint8_t *gray = NULL;

// Frame counter for JPEG processing (only convert every N frames)
static int jpeg_frame_counter = 0;
static const int JPEG_PROCESS_EVERY_N_FRAMES = 3;
static const int GRAYSCALE_TOTAL_PIXELS = 320*240;

// Queue for passing frames to JPEG task
QueueHandle_t jpeg_queue;

// Structure definitions
typedef struct {
    uint8_t override;
    uint8_t frame;
    uint8_t left;
    uint8_t right;
    uint8_t accel;
} counters_t;

// Function prototypes
int compare_ints(const void *a, const void *b);
int get_median_x(const uint8_t *image, int width, int height, int threshold);
void reset_counters(counters_t *counters, bool reset_override);
void otsu_thresholding(camera_fb_t *frame, int *center_x);
void enqueue_stim_command(counters_t *counters, stim_command_t *stim_command, bool override);
void autonavigation_handler(counters_t *counters, camera_fb_t *frame);
void nav_task(void *pvParameters);
void jpeg_task(void *pvParameters);
void nav_createtask(void);
void jpeg_createtask(void);

void init_gray_buffer(void) {
    if (!gray) {
        gray = heap_caps_malloc(GRAYSCALE_TOTAL_PIXELS, MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
        if (!gray) {
            ESP_LOGE(TAG, "Failed to allocate static grayscale buffer in SPIRAM");
        } else {
            ESP_LOGI(TAG, "Allocated static grayscale buffer at %p", gray);
        }
    }
}

// Comparison function for qsort
int compare_ints(const void *a, const void *b) {
    return (*(uint16_t *)a - *(uint16_t *)b);
}

int get_median_x(const uint8_t *image, int width, int height, int threshold) {
    int total_pixels = width * height;

    // Allocate space for possible x-values (worst-case: all white)
    uint16_t *x_coords = (uint16_t *)malloc(total_pixels * sizeof(uint16_t));
    if (!x_coords) {
        ESP_LOGE(TAG, "Failed to allocate memory for x_coords");
        return -1;
    }

    int count = 0;

    // Collect all x-coordinates above threshold
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int idx = y * width + x;
            if (image[idx] >= threshold) {
                x_coords[count++] = x;
            }
        }
    }

    if (count == 0) {
        free(x_coords);
        return -1;  // No white pixels found
    }

    // Sort the x-coordinates
    qsort(x_coords, count, sizeof(uint16_t), compare_ints);

    // Get the median
    int median_x;
    if (count % 2 == 0) {
        median_x = (x_coords[count / 2 - 1] + x_coords[count / 2]) / 2;
    } else {
        median_x = x_coords[count / 2];
    }

    free(x_coords);
    return median_x;
}

void reset_counters(counters_t *counters, bool reset_override) {
    counters->frame = 0;
    counters->left = 0;
    counters->right = 0;
    counters->accel = 0;
    if (reset_override) {
        counters->override = 0;
    }
}

void otsu_thresholding(camera_fb_t *frame, int *center_x) {
    int width = frame->width;
    int height = frame->height;
    const uint8_t *image = frame->buf;
    *center_x = 0;

    int total_pixels = width * height;

    // Convert RGB565 to grayscale using luminosity method
    for (int i = 0; i < total_pixels; i++) {
        uint16_t pixel = ((uint16_t)image[i * 2] << 8) | image[i * 2 + 1]; // Big endian

        uint8_t r = ((pixel >> 11) & 0x1F) << 3;     // 5 bits -> 8 bits
        uint8_t g = ((pixel >> 5) & 0x3F) << 2;      // 6 bits -> 8 bits
        uint8_t b = (pixel & 0x1F) << 3;             // 5 bits -> 8 bits

        gray[i] = (uint8_t)((0.299f * r) + (0.587f * g) + (0.114f * b));
    }

    // Histogram and thresholding as before
    uint32_t histogram[256] = {0};
    uint64_t total_intensity = 0;

    for (int i = 0; i < total_pixels; i++) {
        histogram[gray[i]]++;
        total_intensity += gray[i];
    }

    float avg_pixel_value = total_intensity / (float)total_pixels;
    float histogram_variance = 0;

    for (int i = 0; i < 256; i++) {
        float diff = i - avg_pixel_value;
        histogram_variance += (diff * diff * histogram[i]);
    }
    histogram_variance /= total_pixels;

    float skewness = 0;
    float kurtosis = 0;

    for (int i = 0; i < 256; i++) {
        float diff = i - avg_pixel_value;
        float norm_diff = diff / sqrtf(histogram_variance);
        skewness += powf(norm_diff, 3) * histogram[i];
        kurtosis += powf(norm_diff, 4) * histogram[i];
    }

    skewness /= total_pixels;
    kurtosis /= total_pixels;
    float bimodality_coef = (powf(skewness, 2) + 1) / kurtosis;

    if (bimodality_coef < 0.6f) {
        *center_x = -1;
        ESP_LOGW(TAG, "Bimodality coefficient too low: %f", bimodality_coef);
        // heap_caps_free(gray);
        return;
    }

    float sum = 0, sumB = 0, maxVar = 0;
    int wB = 0, wF = 0, threshold = 0;

    for (int t = 0; t < 256; t++) {
        wB += histogram[t];
        if (wB == 0) continue;
        wF = total_pixels - wB;
        if (wF == 0) break;
        sum += t * histogram[t];
        float mB = sumB / wB;
        float mF = (sum - sumB) / wF;
        float varBetween = wB * wF * (mB - mF) * (mB - mF);
        if (varBetween > maxVar) {
            maxVar = varBetween;
            threshold = t;
        }
        sumB += t * histogram[t];
    }

    *center_x = get_median_x(gray, width, height, threshold);
    ESP_LOGW(TAG, "Threshold: %d, Center X: %d, Bimodality Coef: %f", threshold, *center_x, bimodality_coef);
    // heap_caps_free(gray);
}

void enqueue_stim_command(counters_t *counters, stim_command_t *stim_command, bool override) {
    int16_t log_data[4];

    if (xQueueSend(stim_queue, stim_command, portMAX_DELAY) != pdPASS) {
        ESP_LOGE(TAG, "Failed to send autonavigation stimulation command.");
    }

    if (stim_command->phase2 == autonav_stimulation_pin_left) {
        log_data[0] = 2;
    } else if (stim_command->phase2 == autonav_stimulation_pin_right) {
        log_data[0] = 3;
    } else if (stim_command->phase2 == autonav_stimulation_pin_accel) {
        log_data[0] = 1;
    } else {
        ESP_LOGE(TAG, "Invalid stimulation command phase.");
        return;
    }

    if (override) {
        log_data[1] = 3; // Override
    } else {
        log_data[1] = 2; // Autonav
    }

    log_data[2] = stim_command->amplitude; // Convert to x0.1V
    log_data[3] = stim_command->duration; // Convert to ms    
        
    if (xQueueSend(send_log_queue, log_data, portMAX_DELAY) == pdPASS) {
        send_log_trigger = true;
        xSemaphoreGive(send_smf);
    } else {
        ESP_LOGE(TAG, "Failed to send log command.");
    }
}

void autonavigation_handler(counters_t *counters, camera_fb_t *frame) {
    int flash_centre_x = 0;
    static uint8_t last_centroid_pos = 1; // Made static to persist between calls
    stim_command_t stim_command = {0}; // Initialize to zero

    // Increment frame counter
    counters->frame++;
    
    // Perform Otsu's thresholding
    otsu_thresholding(frame, &flash_centre_x);

    // Initiate turn override once pipe is lost, 
    // Check if the centroid is within the left or right threshold
    if (flash_centre_x == -1) {
        counters->override++;
    } else if (flash_centre_x >= frame->width * (1 - autonav_params_centroid_threshold)) {
        counters->left++;
        last_centroid_pos = 0;
    } else if (flash_centre_x <= frame->width * autonav_params_centroid_threshold) {
        counters->right++;
        last_centroid_pos = 2;
    }
    
    if (counters->override >= autonav_params_override_threshold) {
        if (last_centroid_pos == 0) {
            ESP_LOGW(TAG, "Pipe lost, initiating LEFT turn override.");
            stim_command.duration = (autonav_stimulation_turn_duration) * 100;
            stim_command.amplitude = autonav_stimulation_turn_amplitude;
            stim_command.phase1 = autonav_stimulation_pin_ground;
            stim_command.phase2 = autonav_stimulation_pin_left;
        } else if (last_centroid_pos == 2) {
            ESP_LOGW(TAG, "Pipe lost, initiating RIGHT turn override.");
            stim_command.duration = (autonav_stimulation_turn_duration) * 100;
            stim_command.amplitude = autonav_stimulation_turn_amplitude;
            stim_command.phase1 = autonav_stimulation_pin_ground;
            stim_command.phase2 = autonav_stimulation_pin_right;
        } else {
            ESP_LOGE(TAG, "Pipe lost with NO CLEAR DIRECTION.");
            reset_counters(counters, true);
            return;
        }
        
        enqueue_stim_command(counters, &stim_command, true);
        reset_counters(counters, true);
        return;
    }
    
    // Check if it's time to process counters
    if (counters->frame >= autonav_params_period) {
        if (counters->left >= autonav_params_period * autonav_params_turn_threshold) {
            stim_command.duration = (autonav_stimulation_turn_duration) * 100;
            stim_command.amplitude = autonav_stimulation_turn_amplitude;
            stim_command.phase1 = autonav_stimulation_pin_ground;
            stim_command.phase2 = autonav_stimulation_pin_left;
            
        } else if (counters->right >= autonav_params_period * autonav_params_turn_threshold) {
            stim_command.duration = (autonav_stimulation_turn_duration) * 100;
            stim_command.amplitude = autonav_stimulation_turn_amplitude;
            stim_command.phase1 = autonav_stimulation_pin_ground;
            stim_command.phase2 = autonav_stimulation_pin_right;
            
        } else if (counters->accel >= autonav_params_accel_threshold) {
            stim_command.duration = (autonav_stimulation_accel_duration) * 100;
            stim_command.amplitude = autonav_stimulation_accel_amplitude;
            stim_command.phase1 = autonav_stimulation_pin_ground;
            stim_command.phase2 = autonav_stimulation_pin_accel;
        } else {
            // Reset counters when period is reached but no action is taken
            reset_counters(counters, false);
            return;
        }
        enqueue_stim_command(counters, &stim_command, false);
        reset_counters(counters, false);
    }
}

// Main navigation task - now only handles frame analysis, not JPEG conversion
void nav_task(void *pvParameters) {
    // Disable watchdog for this task
    esp_task_wdt_delete(NULL);
    
    camera_fb_t *frame = NULL;
    camera_fb_t *frame_copy = NULL;

    // Initialize counters
    counters_t counters = {0};

    init_gray_buffer();

    while (1) {
        xSemaphoreTake(proc_smf, portMAX_DELAY);

        if (xQueueReceive(autonav_proc_queue, &frame, portMAX_DELAY) == pdPASS) {   
            // Handle autonavigation with the original frame
            if (autonav_trigger) {
                autonavigation_handler(&counters, frame);
            } else {
                ESP_LOGI(TAG, "Autonavigation disabled, skipping process.");       
            }

            // Only process every Nth frame for JPEG conversion
            jpeg_frame_counter++;
            if (jpeg_frame_counter >= JPEG_PROCESS_EVERY_N_FRAMES) {
                jpeg_frame_counter = 0;
                
                // Create a copy of the frame for JPEG task
                frame_copy = (camera_fb_t *)malloc(sizeof(camera_fb_t));
                
                if (frame_copy != NULL) {
                    // Copy frame metadata (width, height, format)
                    memcpy(frame_copy, frame, sizeof(camera_fb_t));

                    // Allocate and copy the buffer
                    frame_copy->buf = malloc(frame->len);
                    
                    if (frame_copy->buf != NULL) {
                        memcpy(frame_copy->buf, frame->buf, frame->len);

                        // Send to JPEG task
                        if (xQueueSend(jpeg_queue, &frame_copy, 0) != pdPASS) {
                            // Queue full, free the memory
                            ESP_LOGW(TAG, "JPEG queue full, dropping frame");
                            free(frame_copy->buf);
                            free(frame_copy);
                        }
                    } else {
                        ESP_LOGE(TAG, "Failed to allocate buffer for frame copy");
                        free(frame_copy);
                    }
                } else {
                    ESP_LOGE(TAG, "Failed to allocate memory for frame copy");
                }
            }
            
            // Return the original frame
            esp_camera_fb_return(frame);
        }
    }
}

// New separate task for JPEG encoding
void jpeg_task(void *pvParameters) {
    // Disable watchdog for this task too
    esp_task_wdt_delete(NULL);
    
    camera_fb_t *frame = NULL;
    camera_fb_t *output_frame = NULL;
    
    ESP_LOGI(JPEG_TAG, "JPEG encoding task started");
    
    while (1) {
        // Wait for a frame from the navigation task
        if (xQueueReceive(jpeg_queue, &frame, portMAX_DELAY) == pdPASS) {
            // Allocate output frame structure
            output_frame = (camera_fb_t *)malloc(sizeof(camera_fb_t));
            
            if (output_frame == NULL) {
                ESP_LOGE(JPEG_TAG, "Failed to allocate memory for output frame");
                free(frame->buf);  // Free the copied buffer
                free(frame);       // Free the copied frame struct
                continue;
            }
            
            output_frame->buf = NULL;
            output_frame->len = 0;
            
            // Convert to JPEG (this is the heavy operation)
            if (!fmt2jpg(frame->buf, frame->len, frame->width, frame->height, 
                         PIXFORMAT_RGB565, 12, &output_frame->buf, &output_frame->len)) {
                ESP_LOGE(JPEG_TAG, "Failed to encode JPEG image");
                free(output_frame);
                free(frame->buf);
                free(frame);
                continue;
            }
            
            // Send processed frame to the output queue
            if (xQueueSend(send_cam_queue, &output_frame, 0) == pdPASS) {
                send_cam_trigger = true;
                xSemaphoreGive(send_smf);
            } else {
                ESP_LOGE(JPEG_TAG, "Processing frame queue full");
                free(output_frame->buf);
                free(output_frame);
            }
            
            // Free the copied input frame
            free(frame->buf);
            free(frame);
        }
    }
}

void nav_createtask(void) {
    // Create the JPEG processing queue first
    jpeg_queue = xQueueCreate(2, sizeof(camera_fb_t*));
    
    if (jpeg_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create JPEG queue");
        return;
    }
    
    // Create navigation task
    BaseType_t result = xTaskCreate(nav_task, TAG, 8 * 1024, NULL, 2, NULL);

    if (result == pdPASS) {
        ESP_LOGI(TAG, "Started NAV task!");
    } else {
        ESP_LOGE(TAG, "Failed to start NAV task! Check heap memory and stack size.");
        return;
    }
    
    // Create JPEG processing task
    result = xTaskCreate(jpeg_task, JPEG_TAG, 4 * 1024, NULL, 1, NULL);
    
    if (result == pdPASS) {
        ESP_LOGI(TAG, "Started JPEG task!");
    } else {
        ESP_LOGE(TAG, "Failed to start JPEG task! Check heap memory and stack size.");
    }
}