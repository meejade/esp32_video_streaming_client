#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Get stack information for all running tasks
 * 
 * Collects and displays detailed information about all running tasks,
 * including their stack usage, state, and a visual representation of 
 * stack consumption.
 * 
 * @param sort_by_usage If true, sorts tasks by stack usage percentage
 * @return Number of tasks analyzed
 */
uint32_t monitor_task_stacks(bool sort_by_usage);

/**
 * @brief Start a periodic stack monitoring task
 * 
 * Creates a background task that periodically monitors and reports
 * stack usage statistics for all running tasks.
 * 
 * @param interval_seconds Monitoring interval in seconds (0 for default of 10 seconds)
 * @param stack_size Stack size for the monitor task itself (0 for default of 4096 bytes)
 * @param priority Priority for the monitor task (0 for default of tskIDLE_PRIORITY + 1)
 * @return ESP_OK on success, ESP_FAIL on failure
 */
esp_err_t start_stack_monitor(int interval_seconds, uint32_t stack_size, int priority);

#ifdef __cplusplus
}
#endif