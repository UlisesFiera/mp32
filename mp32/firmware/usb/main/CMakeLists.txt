idf_component_register(
    SRCS "main.c" "operations.c" "init.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart esp_driver_spi fatfs sdmmc
)