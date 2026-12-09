idf_component_register(
    SRCS "main.c" "operations.c" "init.c" "commands.c" "utils.c" "json_parse.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart esp_driver_spi fatfs sdmmc
)