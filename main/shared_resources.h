/******************************************************************************
 MACROS
 *****************************************************************************/
#ifndef SHARED_RESOURCES
#define SHARED_RESOURCES

/******************************************************************************
 PUBLIC FUNCTION DECLARATIONS
 *****************************************************************************/

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "freertos/task.h"
#include "esp_camera.h"

extern QueueHandle_t send_cam_queue;
extern QueueHandle_t autonav_proc_queue;
extern QueueHandle_t send_imu_queue;
extern QueueHandle_t stim_queue;
extern QueueHandle_t send_log_queue;

extern int sock;

extern SemaphoreHandle_t proc_smf;
extern SemaphoreHandle_t send_smf;

extern bool send_imu_trigger;
extern bool send_cam_trigger;
extern bool autonav_trigger;
extern bool send_log_trigger;

extern uint8_t autonav_stimulation_pin_accel;
extern uint8_t autonav_stimulation_pin_left;
extern uint8_t autonav_stimulation_pin_right;
extern uint8_t autonav_stimulation_pin_ground;

extern uint8_t autonav_stimulation_accel_amplitude;  
extern uint8_t autonav_stimulation_turn_amplitude;   
extern uint8_t autonav_stimulation_accel_duration; 
extern uint8_t autonav_stimulation_turn_duration; 

extern uint8_t autonav_params_period;                 
extern float autonav_params_centroid_threshold;    
extern float autonav_params_turn_threshold;       
extern uint8_t autonav_params_accel_threshold;    
extern uint8_t autonav_params_override_threshold;      

typedef struct {
    uint16_t duration;
    uint16_t amplitude;
    uint8_t phase1;
    uint8_t phase2;
} stim_command_t; 

#define CAMERA_PIXFORMAT PIXFORMAT_JPEG
#define BYPASS_AUTONAV 1

#ifdef __cplusplus
extern "C" {
#endif

void shared_resource_init(void);

#ifdef __cplusplus
}
#endif

#endif // SHARED_RESOURCES
