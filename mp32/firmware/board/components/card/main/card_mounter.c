#include <stdio.h>
#include "driver/uart.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "esp_err.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

static const char *const CARD_TAG = "MP32_USB_COMM";
static const char *const CARD_SD_PATH = "/sdcard";

int test_card(void)
{
	FILE *file;
	char rbuff[128];
	char path[128];

	ESP_LOGI(CARD_TAG, "Testing write operation...");
	snprintf(path, sizeof(path), "%s%s", CARD_SD_PATH, "/test.txt");
	file = fopen(path, "w");
	if (file == NULL)
	{
		ESP_LOGE(CARD_TAG, "Failed to create file");
		return (1);
	}
	fprintf(file, "Hi!\n");
	fclose(file);
	ESP_LOGI(CARD_TAG, "File written successfully");
	ESP_LOGI(CARD_TAG, "Testing read operation...");
	file = fopen(path, "r");
	if (file == NULL)
	{
		ESP_LOGE(CARD_TAG, "Failed to open file for reading");
		return (1);
	}
	if (fgets(rbuff, sizeof(rbuff), file) != NULL)
		ESP_LOGI(CARD_TAG, "Read from SD: %s", rbuff);
	fclose(file);
	ESP_LOGI(CARD_TAG, "Testing delete operation...");
	if (remove(path) == 0)
		ESP_LOGI(CARD_SD_PATH, "File deleted successfully");
	else
		ESP_LOGE(CARD_SD_PATH, "Failed to delete file");
	ESP_LOGI(CARD_TAG, "All test have passed");
	return (0);
}

int mount_card(void)
{
	esp_err_t 							ret = 0;
	sdmmc_host_t 						host;
	spi_bus_config_t 					bus_cfg;
	sdspi_device_config_t 				slot_config;
	esp_vfs_fat_sdmmc_mount_config_t 	mount_config;
	sdmmc_card_t 						*card;

	host = (sdmmc_host_t)SDSPI_HOST_DEFAULT();
	host.max_freq_khz = 4000;
	bus_cfg = (spi_bus_config_t){
		.mosi_io_num = 23,
		.miso_io_num = 19,
		.sclk_io_num = 18,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
	};
	ESP_ERROR_CHECK(spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA));
	slot_config = (sdspi_device_config_t)SDSPI_DEVICE_CONFIG_DEFAULT();
	slot_config.gpio_cs = 5;
	slot_config.host_id = host.slot;
	mount_config = (esp_vfs_fat_sdmmc_mount_config_t){
		.format_if_mount_failed = false,
		.max_files = 5,
		.allocation_unit_size = 16 * 1024};
	ret = esp_vfs_fat_sdspi_mount(CARD_SD_PATH, &host, &slot_config, &mount_config, &card);
	if (ret != ESP_OK)
	{
		ESP_LOGE(CARD_TAG, "SD card mount failed: %s", esp_err_to_name(ret));
		return (1);
	}
	sdmmc_card_print_info(stdout, card);
	ESP_LOGI(CARD_TAG, "SD card mounted successfully at %s", CARD_SD_PATH);
	return (0);
}

void	log_capacity()
{
	ESP_LOGI(CARD_TAG, "Internal heap total: %u bytes",
			(unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
	ESP_LOGI(CARD_TAG, "Internal heap free: %u bytes",
			(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
	ESP_LOGI(CARD_TAG, "PSRAM total: %u bytes",
			(unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
}

void	mount_sd_card(void)
{
	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	log_capacity();
	if (mount_card())
		return ;
	if (test_card())
		return;
	ESP_LOGI(CARD_TAG, "SD mounting and USB testing ready.");
    return ;
}
