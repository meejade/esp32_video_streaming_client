# TODO - Remove unnecessary dependences here
set(src_dirs    
                cyborg_camera
		        cyborg_stimulation)

set(include_dirs    
                    cyborg_camera
		            cyborg_stimulation
                    ../main)
		    
set(requires    esp32-camera
                esp_http_server
                nvs_flash
                mdns
                esp_timer
                esp_wifi)

idf_component_register(SRC_DIRS ${src_dirs} INCLUDE_DIRS ${include_dirs} REQUIRES ${requires})
