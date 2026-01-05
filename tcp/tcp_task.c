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

#include "tcp_client_init.h"
#include "tcp_client_v4.h"
#include <sys/socket.h>

// Customized
#include "stimulation_task.h"
#include "dac_driver.h"
#include "tcp_task.h"
#include "shared_resources.h"

static const char *TAG = "TCP_TASK";
static const char *TAG_SND = "TCP_SEND_TASK";
static const char *TAG_RCV = "TCP_RCV_TASK";

// Add a flag to indicate connection status
static bool is_connected = false;
static TaskHandle_t recv_task_handle = NULL;
static TaskHandle_t send_task_handle = NULL;

// Function to attempt reconnection to the server
static bool reconnect_to_server(void) {
    ESP_LOGI(TAG, "Attempting to reconnect to server...");
    
    // Close existing socket if it's open
    if (sock >= 0) {
        close(sock);
        sock = -1;
    }
    
    // Wait before attempting reconnection
    vTaskDelay(pdMS_TO_TICKS(5000)); // 5 second delay
    
    // Reinitialize TCP client connection
    esp_err_t err = tcp_v4_reconnect();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to reconnect to server");
        return false;
    }
    
    ESP_LOGI(TAG, "Successfully reconnected to server");
    is_connected = true;
    return true;
}

struct LogPacket {
    char data_type[2];     // 0 for log data
    uint16_t payload_size; // Size of log data
    uint32_t timestamp;    // Timestamp
    int16_t log_data[4];      // Log data (e.g., ADC value)
};

struct ImuPacket {
    char data_type[2];     // 1 for IMU
    uint16_t payload_size; // Should be 20 for IMU
    uint32_t timestamp;    // Timestamp
    int16_t imu_data[7];
};

struct CameraPacket {
    char data_type[2];        // 2 for JPEG
    char pixformat;        // 'J' for JPEG, 'R' for RGB565
    uint32_t payload_size;    // Size of JPEG data
    uint32_t timestamp;       // Timestamp
};

esp_err_t stimulation_handler(char *_buf)
{
    // Example command: PPAATT / 433050 (Pin cfg: 43, Ampl: 3.0V, Duration 5000ms)
    int buf = atoi(_buf); // convert char array to int
    int16_t log_data[4];

    stim_command_t stim_command = {
        .duration = (buf % 100) * 100,                                        // extract duration
        .amplitude = (buf / 100) % 100,  // extract amplitude (in x0.1V)
        .phase2 = (buf / 10000) % 10,                                         // extract pin2
        .phase1 = (buf / 100000),                                             // extract pin1
    };

    if (xQueueSend(stim_queue, &stim_command, portMAX_DELAY) != pdTRUE)
    {
        ESP_LOGE(TAG, "Failed to enqueue stimulation command!");
    }

    if (stim_command.phase2 == autonav_stimulation_pin_left) {
        log_data[0] = 2;
    } else if (stim_command.phase2 == autonav_stimulation_pin_right) {
        log_data[0] = 3;
    } else if (stim_command.phase2 == autonav_stimulation_pin_accel) {
        log_data[0] = 1;
    } else {
        ESP_LOGE(TAG, "Invalid stimulation command phase.");
        return ESP_FAIL;
    }
    
    log_data[1] = 1; // Manual
    log_data[2] = stim_command.amplitude; // Convert to x0.1V
    log_data[3] = stim_command.duration; // Convert to ms
        
    if (xQueueSend(send_log_queue, log_data, portMAX_DELAY) == pdPASS) {
        send_log_trigger = true;
        xSemaphoreGive(send_smf);
    } else {
        ESP_LOGE(TAG, "Failed to send log command.");
    }

    return ESP_OK;
}

esp_err_t command_handler(char *_buf)
{
    /*
    Command is 12 digits; if it is all zeroes, disable autonavigation.
    Command format: PPPPA1A2T1T2 / 123420150606 
        PPPP: Pin configuration (Accel, Left, Right, Ground): 1 2 3 4
        A1: Acceleration Amplitude: 2.0V
        A2: Turn Amplitude: 1.5V
        T1: Accel Duration: 600ms
        T2: Turn Duration: 600ms
    */
    
    if (_buf[0] == '0') {
        autonav_trigger = false;
        ESP_LOGI(TAG, "Autonavigation disabled");
        return ESP_OK;
    }

    // Extract pin configuration (first 4 digits)
    autonav_stimulation_pin_accel = _buf[0] - '0';    // Convert char to int
    autonav_stimulation_pin_left = _buf[1] - '0';
    autonav_stimulation_pin_right = _buf[2] - '0';
    autonav_stimulation_pin_ground = _buf[3] - '0';

    // Extract amplitudes (digits 5-8)
    autonav_stimulation_accel_amplitude = 
        (_buf[4] - '0') * 10 + (_buf[5] - '0');   // Two digits as one number
    autonav_stimulation_turn_amplitude = 
        (_buf[6] - '0') * 10 + (_buf[7] - '0');

    // Extract durations (digits 9-12)
    autonav_stimulation_accel_duration = 
        (_buf[8] - '0') * 10 + (_buf[9] - '0');
    autonav_stimulation_turn_duration = 
        (_buf[10] - '0') * 10 + (_buf[11] - '0');

    autonav_trigger = true;
    ESP_LOGI(TAG, "Autonavigation enabled with config:");
    ESP_LOGI(TAG, "Pins (A,L,R,G): %d,%d,%d,%d", 
             autonav_stimulation_pin_accel,
             autonav_stimulation_pin_left,
             autonav_stimulation_pin_right,
             autonav_stimulation_pin_ground);
    ESP_LOGI(TAG, "Amplitudes (Accel,Turn): %d.%dV, %d.%dV",
             autonav_stimulation_accel_amplitude/10,
             autonav_stimulation_accel_amplitude%10,
             autonav_stimulation_turn_amplitude/10,
             autonav_stimulation_turn_amplitude%10);
    ESP_LOGI(TAG, "Durations (Accel,Turn): %dms, %dms",
             autonav_stimulation_accel_duration*10,
             autonav_stimulation_turn_duration*10);

    return ESP_OK;
}

// Safe send function with error handling
static ssize_t safe_send(int socket, const void *data, size_t size) {
    if (!is_connected) {
        return -1;
    }
    
    ssize_t bytes_sent = send(socket, data, size, 0);
    if (bytes_sent < 0) {
        ESP_LOGE(TAG, "Send failed: errno %d", errno);
        is_connected = false;
    }
    return bytes_sent;
}

void send_data_task(void *pvParameters) {
    int64_t current_time;
    int16_t imu_data[7];
    int16_t log_data[4];
    camera_fb_t *frame = NULL;
    uint8_t stim_command;

    is_connected = true;

    while (1) {
        // Only proceed if connected
        if (!is_connected) {
            vTaskDelay(pdMS_TO_TICKS(500)); // Wait and check again
            continue;
        }

        // Wait for trigger with timeout to check connection periodically
        if (xSemaphoreTake(send_smf, pdMS_TO_TICKS(1000)) != pdTRUE) {
            continue;
        }

        if (send_log_trigger) {
            send_log_trigger = false;

            if (xQueueReceive(send_log_queue, log_data, pdMS_TO_TICKS(100)) == pdPASS) {
                current_time = esp_timer_get_time();

                struct LogPacket log_packet = {
                    .data_type = "DL",
                    .payload_size = sizeof(log_data),
                    .timestamp = current_time,
                    .log_data = {log_data[0], log_data[1], 
                                 log_data[2], log_data[3]},
                };

                // Use safe send function
                if (safe_send(sock, &log_packet, sizeof(log_packet)) < 0) {
                    ESP_LOGE(TAG_SND, "Failed to send log packet");
                }
            }
        }

        if (send_imu_trigger) {
            send_imu_trigger = false;
            
            if (xQueueReceive(send_imu_queue, imu_data, pdMS_TO_TICKS(100)) == pdPASS) { 
                current_time = esp_timer_get_time();

                struct ImuPacket imu_packet = {
                    .data_type = "DI",
                    .payload_size = 21,
                    .timestamp = current_time,
                    .imu_data = {imu_data[0], imu_data[1], imu_data[2], imu_data[3], imu_data[4], imu_data[5], imu_data[6]},
                };

                // Use safe send function
                if (safe_send(sock, &imu_packet, sizeof(imu_packet)) < 0) {
                    ESP_LOGE(TAG_SND, "Failed to send IMU packet");
                }
            }
        }
        
        if (send_cam_trigger) {
            send_cam_trigger = false;

            // ESP_LOGI(TAG_SND, "Sending camera frame...");

            if (xQueueReceive(send_cam_queue, &frame, pdMS_TO_TICKS(100)) == pdPASS) { 
                current_time = esp_timer_get_time();

                size_t len = frame->len;
                uint8_t *buf = frame->buf;

                // ESP_LOGI(TAG_SND, "Frame size: %zu bytes", len);

                struct CameraPacket camera_packet = {
                    .data_type = "DC",
                    .payload_size = len,
                    .timestamp = current_time,
                    .pixformat = (CAMERA_PIXFORMAT == PIXFORMAT_JPEG) ? 'J' : 'R',
                };
                
                // Use safe send for header
                if (safe_send(sock, &camera_packet, sizeof(camera_packet)) < 0) {
                    ESP_LOGE(TAG_SND, "Failed to send camera header packet");
                    // Free the frame resources even if send fails
                    if (BYPASS_AUTONAV == 1) {
                        // ESP_LOGE(TAG_SND, "JPEG format detected, freeing frame buffer");
                        esp_camera_fb_return(frame);
                    } else {
                        // ESP_LOGE(TAG_SND, "Non-JPEG format detected, freeing frame buffer");
                        free(frame->buf);
                        free(frame);
                    }
                    continue;
                } else {
                    // ESP_LOGI(TAG_SND, "Camera header sent successfully");
                }
                
                // Use safe send for data
                if (safe_send(sock, buf, len) < 0) {
                    ESP_LOGE(TAG_SND, "Failed to send camera data packet");
                } else {
                    // ESP_LOGI(TAG_SND, "Camera data sent successfully");
                }

                // Free frame resources
                if (BYPASS_AUTONAV == 1) {
                    // ESP_LOGE(TAG_SND, "JPEG format detected, freeing frame buffer");
                    esp_camera_fb_return(frame);
                } else {
                    // ESP_LOGE(TAG_SND, "Non-JPEG format detected, freeing frame buffer");
                    free(frame->buf);
                    free(frame);
                }
            }
            else {
                ESP_LOGE(TAG_SND, "Failed to receive queue data: errno %d", errno);
            }
        }

        vTaskDelay(pdMS_TO_TICKS(10));

    }
}

// Function to receive commands from the server
void receive_data_task(void *pvParameters) {
    char recv_buffer[128];
    
    is_connected = true;

    while (1) {
        // If not connected, try to reconnect
        if (!is_connected) {
            ESP_LOGW(TAG_RCV, "Connection lost, attempting to reconnect");
            
            // Try to reconnect with backoff strategy
            if (reconnect_to_server()) {
                ESP_LOGI(TAG_RCV, "Reconnection successful");
            } else {
                vTaskDelay(pdMS_TO_TICKS(5000)); // Wait 5 seconds before continuing loop
                continue;
            }
        }

        // Clear buffer and receive data
        memset(recv_buffer, 0, sizeof(recv_buffer));
        int recv_bytes = recv(sock, recv_buffer, sizeof(recv_buffer) - 1, 0);

        if (recv_bytes > 0) {

            char command_type = recv_buffer[0];  // Store the first character
            char* command_data = recv_buffer + 1;  // Point to the rest of the data
                    
            switch(command_type) {
                case 'S':
                    ESP_LOGI(TAG_RCV, "Received stimulation command: %s", command_data);
                    stimulation_handler(command_data);
                    break;
                case 'D':
                    ESP_LOGI(TAG_RCV, "Received data command: %s", command_data);
                    command_handler(command_data);
                    break;
                default:
                    ESP_LOGW(TAG_RCV, "Unknown command: %s", command_data);
                    break;
            }

        } else if (recv_bytes == 0) {
            ESP_LOGW(TAG_RCV, "Server disconnected");
            is_connected = false;
            // Don't exit task, loop will try to reconnect
        } else if (recv_bytes < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                // Non-blocking socket returned no data, this is normal
                vTaskDelay(pdMS_TO_TICKS(10)); // Small delay to avoid busy-waiting
            } else {
                ESP_LOGE(TAG_RCV, "Error receiving data: errno %d", errno);
                is_connected = false;
            }
        }
    }
}

void tcp_send_createtask(void) {
    BaseType_t result = xTaskCreate(send_data_task, TAG_SND, 4 * 1024, NULL, 2, &send_task_handle);
    
    // Check if the task was created successfully
    if (result == pdPASS) {
        ESP_LOGI(TAG_SND, "Started TCP SEND task!");
    } else {
        ESP_LOGE(TAG_SND, "Failed to start TCP SEND task.");
    }
}

void tcp_receive_createtask(void) {
    BaseType_t result = xTaskCreate(receive_data_task, TAG_RCV, 4 * 1024, NULL, 1, &recv_task_handle);
    
    // Check if the task was created successfully
    if (result == pdPASS) {
        ESP_LOGI(TAG_RCV, "Started TCP RECV task!");
    } else {
        ESP_LOGE(TAG_RCV, "Failed to start TCP RECV task.");
    }
}

// Optional function to get connection status
bool tcp_is_connected(void) {
    return is_connected;
}