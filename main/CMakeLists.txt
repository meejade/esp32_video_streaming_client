set(requires    imu 
                nav
                tcp 
                udp
                stack_monitor
                cyborg_components)

set(sources     main.cpp
                shared_resources.c) 

idf_component_register(
    SRCS ${sources}
    INCLUDE_DIRS "."
    REQUIRES ${requires}
)
