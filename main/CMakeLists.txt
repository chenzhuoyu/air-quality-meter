set(SOURCES
    main.c
    display.c
    ssd1351.c
    unscii_16_full.c)

idf_component_register(
    SRCS            ${SOURCES}
    REQUIRES        esp_driver_uart esp_driver_gpio
    INCLUDE_DIRS    "."
)
