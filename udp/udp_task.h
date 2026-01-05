/******************************************************************************
 MACROS
 *****************************************************************************/
#ifndef UDP_TASK
#define UDP_TASK

/******************************************************************************
 PUBLIC FUNCTION DECLARATIONS
 *****************************************************************************/

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "esp_camera.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t udp_initialize(void);
esp_err_t udp_start_task(void);
char* udp_discover_server(void);
#ifdef __cplusplus
}
#endif

#endif // UDP_TASK
