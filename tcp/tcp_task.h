/******************************************************************************
 MACROS
 *****************************************************************************/
#ifndef TCP_TASK
#define TCP_TASK

/******************************************************************************
 PUBLIC FUNCTION DECLARATIONS
 *****************************************************************************/

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "esp_camera.h"

#ifdef __cplusplus
extern "C" {
#endif

void tcp_send_createtask(void);
void tcp_receive_createtask(void);

#ifdef __cplusplus
}
#endif

#endif // TCP_TASK
