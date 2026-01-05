#include <string.h>
#include <stdint.h>
#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <nvs_flash.h>
#include <esp_event.h>
#include "protocol_examples_common.h"

// Include your custom headers
#include "stimulation_task.h"
#include "dac_driver.h"
#include "shared_resources.h"

// Configuration - adjust these as needed
#ifndef CONFIG_EXAMPLE_IPV4_ADDR
#define CONFIG_EXAMPLE_IPV4_ADDR "192.168.0.14"
#endif

#ifndef CONFIG_EXAMPLE_PORT
#define CONFIG_EXAMPLE_PORT 8883
#endif

#define HOST_IP_ADDR CONFIG_EXAMPLE_IPV4_ADDR
#define PORT CONFIG_EXAMPLE_PORT

// Chunking protocol constants
#define MAX_UDP_PAYLOAD 1460 // Maximum UDP payload size to avoid fragmentation
#define HEADER_SIZE 4        // 2 bytes frame ID, 1 byte part number, 1 byte total parts
#define CHUNK_SIZE (MAX_UDP_PAYLOAD - HEADER_SIZE)

static const char *TAG = "UDP_COMPONENT";

// UDP socket and address info
static int udp_sock = -1;
static struct sockaddr_in server_addr;
static socklen_t server_addr_len = sizeof(server_addr);
static bool udp_initialized = false;
static TaskHandle_t udp_task_handle = NULL;

// Frame tracking for chunking protocol
static uint16_t frame_id = 0;

// Packet structures (same as TCP version)
struct LogPacket {
    char data_type[2];     // "DL" for log data
    uint16_t payload_size; // Size of log data
    uint32_t timestamp;    // Timestamp
    int16_t log_data[4];   // Log data (e.g., ADC value)
};

struct ImuPacket {
    char data_type[2];     // "DI" for IMU
    uint16_t payload_size; // Should be 21 for IMU
    uint32_t timestamp;    // Timestamp
    int16_t imu_data[7];
};

struct CameraPacket {
    char data_type[2];     // "DC" for JPEG
    char pixformat;        // 'J' for JPEG, 'R' for RGB565
    uint32_t payload_size; // Size of JPEG data
    uint32_t timestamp;    // Timestamp
};

// Initialize UDP component
esp_err_t udp_initialize(void) {
    esp_err_t ret;

    if (udp_initialized) {
        ESP_LOGW(TAG, "UDP already initialized");
        return ESP_OK;
    }

    // Initialize NVS flash
    ret = nvs_flash_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize NVS: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize TCP/IP network interface
    ret = esp_netif_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize network interface: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create default event loop
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create event loop: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize Wi-Fi or Ethernet connection
    ret = example_connect();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to connect to network: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create UDP socket
    udp_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    struct sockaddr_in local_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(12345), // Replace with desired port
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    bind(udp_sock, (struct sockaddr *)&local_addr, sizeof(local_addr));

    if (udp_sock < 0) {
        ESP_LOGE(TAG, "Unable to create UDP socket: errno %d", errno);
        return ESP_FAIL;
    }

    // Configure server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(PORT);
    inet_pton(AF_INET, HOST_IP_ADDR, &server_addr.sin_addr);

    // Set socket to non-blocking for receive operations
    int flags = fcntl(udp_sock, F_GETFL, 0);
    fcntl(udp_sock, F_SETFL, flags | O_NONBLOCK);

    // Optimize UDP socket buffer size for better performance
    int send_buf = 64 * 1024;
    setsockopt(udp_sock, SOL_SOCKET, SO_SNDBUF, &send_buf, sizeof(send_buf));

    udp_initialized = true;
    ESP_LOGI(TAG, "UDP initialized successfully, target: %s:%d", HOST_IP_ADDR, PORT);
    return ESP_OK;
}

// Optimized chunked send function using sendmsg for camera data
static esp_err_t udp_send_chunked_camera(camera_fb_t *frame) {
    if (!udp_initialized || udp_sock < 0 || !frame) {
        return ESP_FAIL;
    }

    size_t total_size = frame->len;
    uint8_t *data = frame->buf;
    int total_parts = (total_size + CHUNK_SIZE - 1) / CHUNK_SIZE;
    
    // Prepare header and iovec structures for efficient sending
    uint8_t header[HEADER_SIZE];
    struct iovec iov[2];
    struct msghdr msg = {
        .msg_name = &server_addr,
        .msg_namelen = server_addr_len,
        .msg_iov = iov,
        .msg_iovlen = 2,
        .msg_control = NULL,
        .msg_controllen = 0,
        .msg_flags = 0
    };

    // Send each chunk
    for (int part = 0; part < total_parts; part++) {
        int offset = part * CHUNK_SIZE;
        int chunk_size = (offset + CHUNK_SIZE > total_size) ? 
                        (total_size - offset) : CHUNK_SIZE;

        // Prepare header: frame_id (2 bytes) + part_num (1 byte) + total_parts (1 byte)
        header[0] = (frame_id >> 8) & 0xFF;
        header[1] = frame_id & 0xFF;
        header[2] = part;
        header[3] = total_parts;

        // Setup iovec for zero-copy sending
        iov[0].iov_base = header;
        iov[0].iov_len = HEADER_SIZE;
        iov[1].iov_base = data + offset;
        iov[1].iov_len = chunk_size;

        // Send the chunk
        for (int attempt = 0; attempt < 100; attempt ++){
            if (sendmsg(udp_sock, &msg, 0) >= 0) {
                break;
                // ESP_LOGE(TAG, "Failed to send camera chunk %d/%d: errno %d", 
                //         part + 1, total_parts, errno);
            }

            if (attempt == 99) {
                ESP_LOGE(TAG, "Failed to send camera chunk %d/%d after retries", part + 1, total_parts);
                frame_id++; // Increment frame ID for next frame
                return ESP_FAIL;
            }
        }
    }

    frame_id++; // Increment frame ID for next frame
    ESP_LOGD(TAG, "Sent camera frame %d in %d chunks (%zu bytes)", 
            frame_id - 1, total_parts, total_size);
    return ESP_OK;
}

// Command handlers (same logic as TCP version)
esp_err_t udp_stimulation_handler(char *_buf) {
    int buf = atoi(_buf);
    int16_t log_data[4];

    stim_command_t stim_command = {
        .duration = (buf % 100) * 100,
        .amplitude = (buf / 100) % 100,
        .phase2 = (buf / 10000) % 10,
        .phase1 = (buf / 100000),
    };

    if (xQueueSend(stim_queue, &stim_command, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to enqueue stimulation command!");
        return ESP_FAIL;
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
    log_data[2] = stim_command.amplitude; 
    log_data[3] = stim_command.duration; 
        
    if (xQueueSend(send_log_queue, log_data, portMAX_DELAY) == pdPASS) {
        send_log_trigger = true;
        xSemaphoreGive(send_smf);
    } else {
        ESP_LOGE(TAG, "Failed to send log command.");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t udp_command_handler(char *_buf) {
    if (_buf[0] == '0') {
        autonav_trigger = false;
        ESP_LOGI(TAG, "Autonavigation disabled");
        return ESP_OK;
    }

    // Extract configuration (same as TCP version)
    autonav_stimulation_pin_accel = _buf[0] - '0';
    autonav_stimulation_pin_left = _buf[1] - '0';
    autonav_stimulation_pin_right = _buf[2] - '0';
    autonav_stimulation_pin_ground = _buf[3] - '0';

    autonav_stimulation_accel_amplitude = 
        (_buf[4] - '0') * 10 + (_buf[5] - '0');
    autonav_stimulation_turn_amplitude = 
        (_buf[6] - '0') * 10 + (_buf[7] - '0');

    autonav_stimulation_accel_duration = 
        (_buf[8] - '0') * 10 + (_buf[9] - '0');
    autonav_stimulation_turn_duration = 
        (_buf[10] - '0') * 10 + (_buf[11] - '0');

    autonav_trigger = true;
    ESP_LOGI(TAG, "Autonavigation enabled");
    return ESP_OK;
}

// Safe UDP send function for small packets (log, IMU, commands)
static ssize_t udp_send_safe(const void *data, size_t size) {
    if (!udp_initialized || udp_sock < 0) {
        ESP_LOGE(TAG, "UDP not initialized");
        return -1;
    }
    
    ssize_t bytes_sent = sendto(udp_sock, data, size, 0, 
                               (struct sockaddr*)&server_addr, server_addr_len);
    if (bytes_sent < 0) {
        ESP_LOGE(TAG, "UDP send failed: errno %d", errno);
    }
    return bytes_sent;
}/*
 * UDP Component - Lightweight implementation based on TCP component
 * Single file implementation for ESP32
 */

// Main UDP task - handles both send and receive
void udp_task(void *pvParameters) {
    char recv_buffer[128];
    int64_t current_time;
    int16_t imu_data[7];
    int16_t log_data[4];
    camera_fb_t *frame = NULL;

    struct sockaddr_in incoming_sender_addr;
    socklen_t incoming_sender_addr_len = sizeof(incoming_sender_addr);

    ESP_LOGI(TAG, "UDP task started");

    while (1) {
        // Handle incoming commands (non-blocking)
        memset(recv_buffer, 0, sizeof(recv_buffer));
        ssize_t recv_bytes = recvfrom(udp_sock, recv_buffer, sizeof(recv_buffer) - 1, 0,
                                     (struct sockaddr*)&incoming_sender_addr, &incoming_sender_addr_len);        
        if (recv_bytes > 0) {
            char command_type = recv_buffer[0];
            char* command_data = recv_buffer + 1;
            
            switch(command_type) {
                case 'S':
                    ESP_LOGI(TAG, "Received stimulation command: %s", command_data);
                    udp_stimulation_handler(command_data);
                    break;
                case 'D':
                    ESP_LOGI(TAG, "Received data command: %s", command_data);
                    udp_command_handler(command_data);
                    break;
                default:
                    ESP_LOGW(TAG, "Unknown command: %s", recv_buffer);
                    break;
            }
        }

        // Handle outgoing data with semaphore timeout
        if (xSemaphoreTake(send_smf, pdMS_TO_TICKS(10)) == pdTRUE) {
            current_time = esp_timer_get_time();           

            // Send camera data using chunking protocol
            if (send_cam_trigger) {
                send_cam_trigger = false;
                
                if (xQueueReceive(send_cam_queue, &frame, 0) == pdPASS) {
                    ESP_LOGI(TAG, "Sending camera frame %d (%zu bytes)", frame_id, frame->len);

                    // Send camera header packet first
                    struct CameraPacket camera_packet = {
                        .data_type = "DC",
                        .payload_size = frame->len,
                        .timestamp = current_time,
                        .pixformat = (CAMERA_PIXFORMAT == PIXFORMAT_JPEG) ? 'J' : 'R',
                    };
                    
                    // Send header packet
                    if (udp_send_safe(&camera_packet, sizeof(camera_packet)) > 0) {
                        // Send frame data using chunking protocol
                        if (udp_send_chunked_camera(frame) == ESP_OK) {
                            ESP_LOGI(TAG, "Camera frame sent successfully");
                        } else {
                            ESP_LOGE(TAG, "Failed to send camera frame chunks");
                        }
                    } else {
                        ESP_LOGE(TAG, "Failed to send camera header");
                    }

                    // Free frame resources
                    if (BYPASS_AUTONAV == 1) {
                        esp_camera_fb_return(frame);
                    } else {
                        free(frame->buf);
                        free(frame);
                    }
                }
            }

            // Send log data
            if (send_log_trigger) {
                send_log_trigger = false;
                if (xQueueReceive(send_log_queue, log_data, 0) == pdPASS) {
                    struct LogPacket log_packet = {
                        .data_type = "DL",
                        .payload_size = sizeof(log_data),
                        .timestamp = current_time,
                        .log_data = {log_data[0], log_data[1], 
                                   log_data[2], log_data[3]},
                    };
                    udp_send_safe(&log_packet, sizeof(log_packet));
                }
            }

            // Send IMU data
            if (send_imu_trigger) {
                send_imu_trigger = false;
                if (xQueueReceive(send_imu_queue, imu_data, 0) == pdPASS) {
                    struct ImuPacket imu_packet = {
                        .data_type = "DI",
                        .payload_size = 21,
                        .timestamp = current_time,
                        .imu_data = {imu_data[0], imu_data[1], imu_data[2], 
                                   imu_data[3], imu_data[4], imu_data[5], imu_data[6]},
                    };
                    udp_send_safe(&imu_packet, sizeof(imu_packet));
                }
            }
        }

        vTaskDelay(pdMS_TO_TICKS(1)); // Minimal delay to prevent watchdog issues
    }
}

// Create UDP task
esp_err_t udp_start_task(void) {
    if (!udp_initialized) {
        ESP_LOGE(TAG, "UDP not initialized. Call udp_init() first.");
        return ESP_FAIL;
    }

    BaseType_t result = xTaskCreate(udp_task, "UDP_TASK", 4 * 1024, NULL, 2, &udp_task_handle);
    
    if (result == pdPASS) {
        ESP_LOGI(TAG, "UDP task started successfully!");
        return ESP_OK;
    } else {
        ESP_LOGE(TAG, "Failed to start UDP task.");
        return ESP_FAIL;
    }
}

// Cleanup function
void udp_cleanup(void) {
    if (udp_task_handle) {
        vTaskDelete(udp_task_handle);
        udp_task_handle = NULL;
    }
    
    if (udp_sock >= 0) {
        close(udp_sock);
        udp_sock = -1;
    }
    
    udp_initialized = false;
    ESP_LOGI(TAG, "UDP cleanup completed");
}

// Get initialization status
bool udp_is_initialized(void) {
    return udp_initialized;
}