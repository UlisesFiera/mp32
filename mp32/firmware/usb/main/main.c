#include <stdio.h>
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "esp_err.h"
#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "GPIO_TEST";

void	app_main(void)
{
	uint8_t		buffer[128];
	int			len = 0;
	esp_err_t	ret = 0;

	sdmmc_host_t host = SDSPI_HOST_DEFAULT();
	host.max_freq_khz = 4000;
	spi_bus_config_t bus_cfg = {
		.mosi_io_num = 23,
		.miso_io_num = 19,
		.sclk_io_num = 18,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
	};

	ESP_ERROR_CHECK(spi_bus_initialize(
		host.slot,
		&bus_cfg,
		SDSPI_DEFAULT_DMA));

	sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
	slot_config.gpio_cs = 5;
	slot_config.host_id = host.slot;

	esp_vfs_fat_sdmmc_mount_config_t mount_config = {
		.format_if_mount_failed = false,
		.max_files = 5,
		.allocation_unit_size = 16 * 1024};

	sdmmc_card_t *card;

	ret = esp_vfs_fat_sdspi_mount(
		"/sdcard",
		&host,
		&slot_config,
		&mount_config,
		&card);
	if (ret != ESP_OK)
	{
		ESP_LOGE(TAG, "SD card mount failed: %s", esp_err_to_name(ret));
		return ;
	}
	sdmmc_card_print_info(stdout, card);

	printf("SD card mounted successfully.\n");
	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	while (1)
	{
		len = uart_read_bytes(UART_NUM_0, buffer, sizeof(buffer) - 1, pdMS_TO_TICKS(1000));
		if (len > 0)
		{
			buffer[len] = '\0';
			printf("Received %d bytes: ", len);
			for (int i = 0; i < len; i++)
				printf("%02X ", buffer[i]);
			printf("\n");
        }
	}
}
