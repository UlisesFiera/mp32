idf_component_register(
    SRCS "main/card_mounter.c"
    INCLUDE_DIRS "main"
    REQUIRES
        esp_driver_uart
        esp_driver_spi
        esp_driver_sdspi
        esp_driver_sdmmc
        esp_driver_gpio
        fatfs
        sdmmc
        heap
)