set(include_dirs    "."
                    "../main"
                    "../cyborg_components/cyborg_stimulation")

set(requires        esp32-camera
                    freertos
                    nvs_flash)

idf_component_register(
    SRCS            "stack_monitor_task.c"
    INCLUDE_DIRS    ${include_dirs}
    REQUIRES        ${requires}
)
