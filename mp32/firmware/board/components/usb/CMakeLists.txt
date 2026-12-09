idf_component_register(
    SRCS "main/usb_controller.c" "main/operations.c" "main/init.c" "main/commands.c" "main/utils.c" "main/json_parse.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart esp_driver_spi fatfs sdmmc
)