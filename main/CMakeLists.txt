set(SOURCES
    main.c)

idf_component_register(
    SRCS            ${SOURCES}
    REQUIRES        esp_driver_uart esp_driver_gpio
    INCLUDE_DIRS    "."
)
