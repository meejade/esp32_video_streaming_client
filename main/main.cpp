//imu-timer
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <freertos/timers.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_log.h>
#include "imu_driver.h"

// Inititalization
#include "tcp_client_init.h"
#include "tcp_client_v4.h"
#include "dac_driver.h"
#include "shared_resources.h"

#include <string.h> // For memcpy
#include <stdint.h> // For int16_t, int64_t
#include <sys/socket.h>

// Tasks
#include "cyborg_who_camera.h"
#include "stimulation_task.h"
#include "udp_task.h"
#include "imu_task.h"
#include "tcp_task.h"
#include "nav_task.h"
#include "stack_monitor_task.h"

int sock;

static void GPIO_configurate();

extern "C" void app_main() {
    // Shared resource initializations
    shared_resource_init();

    // Component initializations 
	imu_init();
	tcp_v4_init();
    // udp_initialize();
    camera_init(CAMERA_PIXFORMAT, FRAMESIZE_UXGA, 2);

    // Discover server address

    char* server_ip = udp_discover_server();

    // Socket initialization    
	sock = tcp_client(server_ip);
    
	// Hardware Configuration
	GPIO_configurate();
	    
    // Task creation
    tcp_send_createtask();
    tcp_receive_createtask();
    // udp_start_task();
	stimulation_createtask();
	camera_createtask();
    imu_createtask();
    nav_createtask();

    // start_stack_monitor(5, 0, 0);
}

static void GPIO_configurate()
{
	// TODO: When I move this to dac_driver.c, I faced problem. Why?
    gpio_reset_pin(GPIO_LDAC);
    gpio_config_t cfg;
    cfg.pin_bit_mask = 1ULL << GPIO_LDAC;
    cfg.mode         = GPIO_MODE_OUTPUT;
    cfg.pull_up_en   = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type    = GPIO_INTR_DISABLE;
    gpio_config(&cfg);
}
