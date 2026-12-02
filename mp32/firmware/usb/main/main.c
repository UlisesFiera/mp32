#include "usb.h"

static const char *TAG = "MP32_USB_COMM";
static const char *SD_PATH = "/sdcard";

int list_files(void)
{
	DIR				*dir;
	struct dirent	*entry;

	dir = opendir(SD_PATH);
	if (dir == NULL)
	{
		ESP_LOGE(TAG, "Cannot open directory: %s", SD_PATH);
		return (1);
	}
	if ((entry = readdir(dir)) == NULL)
	{
		ESP_LOGE(TAG, "Empty SD card. Writing test file...");
		return (0);
	}
	ESP_LOGI(TAG, "Listing contents in %s...", SD_PATH);
	while ((entry = readdir(dir)) != NULL)
		ESP_LOGI(TAG, "Found: %s", entry->d_name);
	closedir(dir);
	return (0);
}

int	test_card(void)
{
	FILE *file;
	char rbuff[128];
	char path[128];

	if (list_files())
		return (1);
	ESP_LOGI(TAG, "Testing write operation...");
	snprintf(path, sizeof(path), "%s%s", SD_PATH, "/test.txt");
	file = fopen(path, "w");
	if (file == NULL)
	{
		ESP_LOGE(TAG, "Failed to create file");
		return (1);
	}
	fprintf(file, "Hi!\n");
	fclose(file);
	ESP_LOGI(TAG, "File written successfully");
	ESP_LOGI(TAG, "Testing read operation...");
	file = fopen(path, "r");
	if (file == NULL)
	{
		ESP_LOGE(TAG, "Failed to open file for reading");
		return (1);
	}
	if (fgets(rbuff, sizeof(rbuff), file) != NULL)
		ESP_LOGI(TAG, "Read from SD: %s", rbuff);
	fclose(file);
	ESP_LOGI(TAG, "Testing delete operation...");
	if (remove(path) == 0)
		ESP_LOGI(SD_PATH, "File deleted successfully");
	else
		ESP_LOGE(SD_PATH, "Failed to delete file");
	ESP_LOGI(TAG, "All test have passed");
	return (0);
}

int	mount_card(void)
{
	esp_err_t							ret = 0;
	sdmmc_host_t						host;
	spi_bus_config_t 					bus_cfg;
	sdspi_device_config_t 				slot_config;
	esp_vfs_fat_sdmmc_mount_config_t	mount_config;
	sdmmc_card_t						*card;

	host = (sdmmc_host_t) SDSPI_HOST_DEFAULT();
	host.max_freq_khz = 4000;
	bus_cfg = (spi_bus_config_t) {
		.mosi_io_num = 23,
		.miso_io_num = 19,
		.sclk_io_num = 18,
		.quadwp_io_num = -1,
		.quadhd_io_num = -1,
	};
	ESP_ERROR_CHECK(spi_bus_initialize(host.slot, &bus_cfg, SDSPI_DEFAULT_DMA));
	slot_config = (sdspi_device_config_t) SDSPI_DEVICE_CONFIG_DEFAULT();
	slot_config.gpio_cs = 5;
	slot_config.host_id = host.slot;
	mount_config = (esp_vfs_fat_sdmmc_mount_config_t) {
		.format_if_mount_failed = false,
		.max_files = 5,
		.allocation_unit_size = 16 * 1024};
	ret = esp_vfs_fat_sdspi_mount(SD_PATH, &host, &slot_config, &mount_config, &card);
	if (ret != ESP_OK)
	{
		ESP_LOGE(TAG, "SD card mount failed: %s", esp_err_to_name(ret));
		return (1);
	}
	sdmmc_card_print_info(stdout, card);
	ESP_LOGI(TAG, "SD card mounted successfully at %s", SD_PATH);
	return (0);
}

void	app_main(void)
{
	uint8_t	buffer[128];
	int		len = 0;

	if (mount_card())
		return ;
	if (test_card())
		return;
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
