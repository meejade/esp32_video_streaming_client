set(include_dirs    "."
                    "../main"
                    "../cyborg_components/cyborg_stimulation")

set(requires        esp32-camera)

idf_component_register(
    SRCS            "nav_task.c"
    INCLUDE_DIRS    ${include_dirs}
    REQUIRES        ${requires}
)
