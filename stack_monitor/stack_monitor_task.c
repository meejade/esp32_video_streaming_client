#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define STACK_MONITOR_TAG "STACK_MONITOR"

// Manually tracked task stack sizes in words (not bytes)
typedef struct {
    const char* name;
    TaskHandle_t* handle;
    uint32_t stack_size_words;
} tracked_task_info_t;

static tracked_task_info_t tracked_tasks[] = {
    {"CAMERA_TASK", NULL, 4 * 1024},
    {"STIMULATION_TASK", NULL, 4 * 1024},
    {"IMU_TASK", NULL, 4 * 1024},
    {"NAV_TASK", NULL, 8 * 1024},
    {"STACK_MONITOR_TASK", NULL, 4 * 1024},
    {"TCP_SEND_TASK", NULL, 4 * 1024},
    {"TCP_RCV_TASK", NULL, 4 * 1024},
    {"cam_task", NULL, 4 * 1024},
};

#define TRACKED_TASK_COUNT (sizeof(tracked_tasks) / sizeof(tracked_task_info_t))

uint32_t get_tracked_stack_size(TaskHandle_t handle, const char* name) {
    for (int i = 0; i < TRACKED_TASK_COUNT; ++i) {
        if ((tracked_tasks[i].handle && *tracked_tasks[i].handle == handle) ||
            (tracked_tasks[i].name && strcmp(tracked_tasks[i].name, name) == 0)) {
            return tracked_tasks[i].stack_size_words * sizeof(StackType_t); // Convert to bytes
        }
    }
    return 0;
}

void monitor_task_stacks(void) {
    UBaseType_t task_count = uxTaskGetNumberOfTasks();
    TaskStatus_t* status_array = malloc(task_count * sizeof(TaskStatus_t));
    if (!status_array) {
        ESP_LOGE(STACK_MONITOR_TAG, "Malloc failed");
        return;
    }

    uint32_t total_runtime;
    task_count = uxTaskGetSystemState(status_array, task_count, &total_runtime);

    printf("\n=== Stack Usage Monitor ===\n");
    printf("Task Name       | Used / Total (bytes) | Usage %% | High Water |\n");
    printf("----------------+------------------------+---------+-------------+\n");

    for (int i = 0; i < task_count; ++i) {
        TaskStatus_t* t = &status_array[i];
        uint32_t total_stack_bytes = get_tracked_stack_size(t->xHandle, t->pcTaskName);
        uint32_t high_water_bytes = t->usStackHighWaterMark * sizeof(StackType_t);

        if (total_stack_bytes == 0) continue;  // Skip untracked tasks

        uint32_t used = total_stack_bytes - high_water_bytes;
        float usage = 100.0f * used / total_stack_bytes;

        printf("%-16s | %6lu / %6lu        | %6.1f%% | %8lu B  |\n",
               t->pcTaskName, used, total_stack_bytes, usage, high_water_bytes);
    }

    printf("----------------+------------------------+---------+-------------+\n");

    free(status_array);
}

void stack_monitor_task(void* pvParameters) {
    int interval_seconds = (int)pvParameters;
    if (interval_seconds <= 0) interval_seconds = 10;

    ESP_LOGI(STACK_MONITOR_TAG, "Stack monitor started with interval: %d sec", interval_seconds);
    while (1) {
        monitor_task_stacks();
        vTaskDelay(pdMS_TO_TICKS(interval_seconds * 1000));
    }
}

esp_err_t start_stack_monitor(int interval_seconds, uint32_t stack_size, int priority) {
    TaskHandle_t task_handle = NULL;

    if (stack_size == 0) stack_size = 4096;
    if (priority == 0) priority = tskIDLE_PRIORITY + 1;

    BaseType_t result = xTaskCreate(
        stack_monitor_task,
        "STACK_MONITOR_TASK",
        stack_size,
        (void*)interval_seconds,
        priority,
        &task_handle
    );

    return (result == pdPASS) ? ESP_OK : ESP_FAIL;
}