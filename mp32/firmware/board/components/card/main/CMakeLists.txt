idf_component_register(
    SRCS "card_mounter.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_uart esp_driver_spi fatfs sdmmc
)