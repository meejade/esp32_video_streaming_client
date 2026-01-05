
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_timer.h>
#include <esp_log.h>

#include <string.h> // For memcpy
#include <stdint.h> // For int16_t, int64_t
#include <sys/socket.h>

#include "tcp_client_init.h"
#include "tcp_client_v4.h"

// Customized
#include "stimulation_task.h"
#include "dac_driver.h"
#include "tcp_task.h"
#include "shared_resources.h"

SemaphoreHandle_t proc_smf;
SemaphoreHandle_t send_smf;

TimerHandle_t tmr;

bool send_cam_trigger;
bool send_imu_trigger;
bool autonav_trigger;
bool send_log_trigger;

QueueHandle_t send_cam_queue;
QueueHandle_t autonav_proc_queue;
QueueHandle_t send_imu_queue;
QueueHandle_t stim_queue;
QueueHandle_t send_log_queue;

uint8_t autonav_stimulation_pin_accel;
uint8_t autonav_stimulation_pin_left;
uint8_t autonav_stimulation_pin_right;
uint8_t autonav_stimulation_pin_ground;

uint8_t autonav_stimulation_accel_amplitude; 
uint8_t autonav_stimulation_turn_amplitude ; 
uint8_t autonav_stimulation_turn_duration; 
uint8_t autonav_stimulation_accel_duration; 

uint8_t autonav_params_period; 
float autonav_params_centroid_threshold; 
float autonav_params_turn_threshold; 
uint8_t autonav_params_accel_threshold; 
uint8_t autonav_params_override_threshold; 

void shared_resource_init(){    

    send_cam_queue = xQueueCreate(5, sizeof(camera_fb_t *));
    autonav_proc_queue = xQueueCreate(5, sizeof(camera_fb_t *));
    send_imu_queue = xQueueCreate(10, sizeof(int16_t) * 7); 
    stim_queue = xQueueCreate(10, sizeof(stim_command_t)); 
    send_log_queue = xQueueCreate(2, sizeof(int16_t) * 4); 

    send_imu_trigger = false;
    send_cam_trigger = false;
    autonav_trigger = false;
    send_log_trigger = false;

	proc_smf = xSemaphoreCreateBinary();
	send_smf = xSemaphoreCreateBinary();

    autonav_stimulation_pin_accel           = 1;
    autonav_stimulation_pin_left            = 2;
    autonav_stimulation_pin_right           = 3;
    autonav_stimulation_pin_ground          = 4;

    autonav_stimulation_accel_amplitude     = 15; // amplitude of acceleration stimulation (in x0.1v)
    autonav_stimulation_turn_amplitude      = 12; // amplitude of turn stimulation (in x0.1v)
    autonav_stimulation_accel_duration      = 6; // duration of stimulation (in x0.1s)
    autonav_stimulation_turn_duration       = 6; // duration of stimulation (in x0.1s)

    autonav_params_period                   = 10; // number of camera frames for a stimulation block
    autonav_params_centroid_threshold       = 0.25; // camera image left/right percentile thresholds (0.25: 80 and 240)
    autonav_params_turn_threshold           = 0.6; // percentage of frames needed in a stimulation block to initiate turn
    autonav_params_accel_threshold          = 3; // number of stimulation blocks with no turns to initiate acceleration
    autonav_params_override_threshold       = 10; // number of camera frames with no pipe to initiate turn override
}

