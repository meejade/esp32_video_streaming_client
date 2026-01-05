set(src_dirs    ./imu_driver/imu_driver.c
                ./imu_driver/imu_task.c
                )

# Solve hardcoded dependency
file(TO_CMAKE_PATH "$ENV{IDF_PATH}/components/esp_rom/esp32s3/include/esp32s3/rom" IDF_ROM_PATH)
set(include_dirs    "${IDF_ROM_PATH}"
                    ../main
                    imu_driver)

set(requires    driver
                esp_timer
                esp32-camera)       

idf_component_register(SRCS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})