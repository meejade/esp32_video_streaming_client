/************************************************************************************************************
Module:       stimulation_task.c

Revision:     2.0

Description:  Stimulation task which generates control signal

Notes:        ---

History:
Date          Name      Changes
-----------   ----      -------------------------------------------------------------------------------------
AUG/2018      VT        Van Than began coding    (VT = Van Than)
MAR/2023      HD        Huu Duoc cleans the code by adding comments and add more functions
JAN/2024      HD        Modify its for ESP32-S3

COPYRIGHT © 2022  HUU DUOC.  ALL RIGHTS RESERVED.

THIS SOURCE IS HUU DUOC PROPRIETARY AND CONFIDENTIAL!  NO PART OF THIS
SOURCE MAY BE DISCLOSED IN ANY MANNER TO A THIRD PARTY WITHOUT PRIOR WRITTEN
CONSENT OF HUU DUOC.
************************************************************************************************************/
/******************************************************************************
 INCLUDE SECTIONS
 *****************************************************************************/
// C Standard Libraries
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

// FreeRTOS
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

// ESP-IDF
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_log.h"
#include "sdkconfig.h"

// Customized
#include "stimulation_task.h"
#include "dac_driver.h"
#include "shared_resources.h"

/******************************************************************************
 DEFINES
 *****************************************************************************/
#define STIMULATION_TASK_PRIORITY        (1) // TASK PRIORITY
#define STIMULATION_TASK_STACK           (4 * 1024) // TASK STACK SIZE

/******************************************************************************
 GLOBAL VARIABLES
 *****************************************************************************/
// TODO: Optimize the size of these variables and remember to sync with the GUI programs
static const uint16_t   stim_cycle_duration = 24;
bool                    stim_channel_active[NO_CHANNEL_STI];

gptimer_handle_t   stimulation_gptimer = NULL;
SemaphoreHandle_t stim_lock_smf;
SemaphoreHandle_t stim_timer_smf;

/******************************************************************************
 STATIC VARIABLES
 *****************************************************************************/
static const char *TAG = "STIMULATION_TASK";

/******************************************************************************
 PRIVATE FUNCTION PROTOTYPE
 *****************************************************************************/
static void stimulation_runtask(void *pvParameters);    // The core function of the stimulation task
static uint8_t stimulation_mappingactivechannels(uint8_t phase1, uint8_t phase2);   // Create a map selected channels
static void stimulation_initializetimer(void);
static bool IRAM_ATTR stimulation_runtimerinterrupt(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_data);
static void stimulation_stop(void);

/******************************************************************************
 PUBLIC FUNCTION DEFINITIONS
 *****************************************************************************/
/**
@Function:
  void stimulation_createtask(void)
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Initialize the stimulation task
@Notes:
  ---
@Author, Date:
  HuuDuoc, Jan/2024
**/
void stimulation_createtask(void)
{
  stim_lock_smf = xSemaphoreCreateBinary();
  stim_timer_smf = xSemaphoreCreateBinary();
  
  xSemaphoreGive(stim_lock_smf); // Initially available
  
  BaseType_t result = xTaskCreate(&stimulation_runtask, TAG, STIMULATION_TASK_STACK, NULL, STIMULATION_TASK_PRIORITY, NULL);

  // Check if the task was created successfully
  if (result == pdPASS) {
      ESP_LOGI(TAG, "Started STIMULATION task!");
  } else {
      ESP_LOGE(TAG, "Failed to start STIMULATION task.");
  }
}
/******************************************************************************
 PRIVATE FUNCTION DEFINITIONS
 *****************************************************************************/
/**
@Function:
  static void stimulation_runtask(void *pvParameters)
@Input Parameters:
  ---
@Output Parameters:
  ---
@Description:
  Run stimulation task
@Notes:
  ---
@Author, Date:
  HuuDuoc, Jan/2024
**/
static void stimulation_runtask(void *pvParameters)
{
    // --------- Local variables TODO: Optimize the size of these variables and remember to sync with the GUI programs
    uint8_t  stim_mapping         = 0;
    uint16_t stim_duration_pulse  = 0;
    uint16_t stim_pulse_ctr       = 0;
    stim_command_t stim_command;

    // --------- Setup global variables
    memset(stim_channel_active, false, sizeof(stim_channel_active));

    // --------- Initialize DAC Driver
    DAC_Init();

    ESP_LOGI(TAG, "Started stimulation task successfully!");

    // ---------- Main Loop
    while(1)
    {
      // Initialization block
      if (uxQueueMessagesWaiting(stim_queue) > 0) // Checks for items in queue
      {
        if (xSemaphoreTake(stim_lock_smf, 0) == pdTRUE) // Takes semaphore for initialization if available
        {
          xQueueReceive(stim_queue, &stim_command, 0); // Takes earliest item in queue

          // Stop the current stimulation if there is any
          DAC_Reset_Value(); // Reset all the channels to zero
          DAC_Set_Floating_All(); // Set all the channel to power-down mode with high impedance

          // Calculate the numbers of pulses to cycle through based on stimulation duration and pulse duration     
          stim_pulse_ctr = 0;
          stim_duration_pulse = stim_command.duration/stim_cycle_duration;

          // Mapping active channel and assign phases
          stim_mapping = stimulation_mappingactivechannels(stim_command.phase1, stim_command.phase2); // Needed for the DAC (figure a way around this!)

          // Turn on the active channels. Then, we only need to write to their registers to alter the outputs
          DAC_Set_PowerUp(stim_mapping);

          // Start the timer for the stimulation
          stimulation_initializetimer();
          gptimer_start(stimulation_gptimer);

          ESP_LOGE(TAG, "Duration: %u, Pulses: %u, Map: %u", stim_command.duration, stim_duration_pulse, stim_mapping);
        
          continue;
        }
      }

    	if (xSemaphoreTake(stim_timer_smf, 0) == pdTRUE)
      {  
        stim_pulse_ctr++;

        if (stim_pulse_ctr > stim_duration_pulse) // The stimulation expires and it is time to stop the stimulation
        {
          stimulation_stop();
        }
        else // ^ 1 flips the bit, so Phase 1 and 2 are always opposite of each other
        {
          DAC_Set_Value(stim_command.phase1, (stim_pulse_ctr % 2 ^ 1) * (uint16_t)((stim_command.amplitude) * 0.1 * DAC_CONVERSION)); 
          DAC_Set_Value(stim_command.phase2, (stim_pulse_ctr % 2) * (uint16_t)((stim_command.amplitude) * 0.1 * DAC_CONVERSION)); 
        }

        continue;
      }

      vTaskDelay(pdMS_TO_TICKS(10)); // small delay only if there is no stimulation happening
    }
}

static uint8_t stimulation_mappingactivechannels(uint8_t phase1, uint8_t phase2)
{
    uint8_t stim_mapping;

    stim_mapping = 0x00;

    memset(stim_channel_active, false, sizeof(stim_channel_active));

    stim_channel_active[phase1 - 1] = true;
    stim_channel_active[phase2 - 1] = true;

    // Set mapping based on active channels
    for (int i = 0; i < NO_CHANNEL_STI; i++) {
      if (stim_channel_active[i]) {
          stim_mapping |= (1 << (i + 2)); // Maps channels correctly (0 → 0x04, 1 → 0x08, etc.)
      }
  }
    return stim_mapping;
}

// Timer initialization
static void stimulation_initializetimer(void)
{
    if (stimulation_gptimer == NULL) {
        // Timer configuration (only done once)
        gptimer_config_t timer_config = {
            .clk_src       = GPTIMER_CLK_SRC_DEFAULT,
            .direction     = GPTIMER_COUNT_UP,
            .resolution_hz = 1000000,                    // 1MHz, 1 tick=1us
        };

        // Initialize timer only if not already created
        ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &stimulation_gptimer));
        
        gptimer_event_callbacks_t cbs = {
            .on_alarm = stimulation_runtimerinterrupt,
        };
        ESP_ERROR_CHECK(gptimer_register_event_callbacks(stimulation_gptimer, &cbs, 0));

        gptimer_alarm_config_t alarm_config = {
            .alarm_count = stim_cycle_duration * 1000,
            .reload_count = 0,
            .flags.auto_reload_on_alarm = true
        };
        
        ESP_ERROR_CHECK(gptimer_set_alarm_action(stimulation_gptimer, &alarm_config));
    }

    ESP_ERROR_CHECK(gptimer_enable(stimulation_gptimer));
    
    ESP_LOGI(TAG, "Timer initialized successfully!");
}

// Stop stimulation function
static void stimulation_stop(void)
{
    ESP_LOGI(TAG, "Stimulation completed, stopping process...");

    DAC_Set_Floating_All();
    
    // Just stop the timer, don't delete it
    esp_err_t ret = gptimer_stop(stimulation_gptimer);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Timer stopped successfully");
    } else {
        ESP_LOGE(TAG, "Failed to stop timer: %s", esp_err_to_name(ret));
    }
    
    // Disable but don't delete
    ESP_ERROR_CHECK(gptimer_disable(stimulation_gptimer));
    
    xSemaphoreGive(stim_lock_smf);
    vTaskDelay(pdMS_TO_TICKS(10));
}

// ISR function
static bool IRAM_ATTR stimulation_runtimerinterrupt(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_data)
{
  // Give the semaphore from the ISR to unblock the main task
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(stim_timer_smf, &xHigherPriorityTaskWoken);

  // If giving the semaphore unblocked a higher-priority task, request a context switch
  if (xHigherPriorityTaskWoken == pdTRUE) {
      portYIELD_FROM_ISR(); // Perform a context switch if needed
  }

  // Return true to indicate that the interrupt was handled
  return true;
}
