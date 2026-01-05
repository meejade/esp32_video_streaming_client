idf_build_get_property(target IDF_TARGET)

if(${target} STREQUAL "linux")
    set(requires esp_event esp_stubs protocol_examples_common nvs_flash)
else()
    set(requires esp_event esp_timer esp32-camera esp_netif nvs_flash esp_partition)
endif()

set(include_dirs    "."
                    "../cyborg_components/cyborg_stimulation"
                    "../main")

idf_component_register(
    SRCS            "tcp_client_init.c" "tcp_client_v4.c" "tcp_task.c" 
    INCLUDE_DIRS    ${include_dirs}
    REQUIRES        ${requires}
)
