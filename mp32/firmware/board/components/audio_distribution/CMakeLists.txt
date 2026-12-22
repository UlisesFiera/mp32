idf_component_register(
    SRCS "main/audio_distribution.c" "main/bluetooth.c"
    INCLUDE_DIRS "main"
    REQUIRES
        bt
        nvs_flash
        audio_pipeline
        audio_stream
        esp_peripherals
        playlist
        esp-adf-libs
        esp_timer
        esp_driver_gpio
        esp_driver_spi
        esp_driver_sdmmc
        esp_driver_sdspi
        fatfs
        sdmmc
        bluetooth_service
)