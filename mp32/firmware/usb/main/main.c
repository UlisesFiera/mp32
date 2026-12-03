#include "usb.h"

static const char *TAG = "MP32_USB_COMM";
static const char *SD_PATH = "/sdcard";

int receive_file(const char *dest, size_t file_size)
{
	FILE	*file;
	uint8_t	buffer[1024];
	size_t	remaining = file_size;
	size_t	received = 0;
	size_t	written = 0;
	size_t	to_read = 0;
	int		len = 0;

	file = fopen(dest, "wb");
	if (file == NULL)
	{
		ESP_LOGE(TAG, "Cannot create file: %s", dest);
		return (1);
	}
	while (remaining > 0)
	{
		to_read = (remaining < sizeof(buffer)) ? remaining : sizeof(buffer);
		len = uart_read_bytes(UART_NUM_0, buffer, to_read, portMAX_DELAY);
		if (len <= 0)
			continue ;
		received = (size_t)len;
		written = fwrite(buffer, 1, received, file);
		if (written != received)
		{
			ESP_LOGE(TAG, "SD card write failed");
			fclose(file);
			return (1);
		}
		remaining -= received;
		ESP_LOGI(TAG, "\rWritten: %i, remaining: %i", written, remaining);
	}
	fclose(file);
	ESP_LOGI(TAG, "File received successfully: %s", dest);
	ESP_LOGI(TAG, "Bytes written: %zu", file_size);
	return (0);
}

int wait_for_file_size(size_t *file_size)
{
	char			buffer[32];
	size_t			index = 0;
	uint8_t			c;
	int				len = 0;
	char 			*end;
	unsigned long	value;

	while (1)
	{
		len = uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY);
		if (len <= 0)
			continue;
		if (c == '\n' || c == '\r')
		{
			if (index > 0)
				break ;
			continue ;
		}
		if (index < sizeof(buffer) - 1)
			buffer[index++] = (char)c;
		else
			return (1);
	}
	buffer[index] = '\0';
	value = strtoul(buffer, &end, 10);
	if (*buffer == '\0' || *end != '\0' || value == 0)
		return (1);
	*file_size = (size_t)value;
	return (0);
}

char	*get_filename(char *path)
{
	char	*filename = strrchr(path, '/');
	char	*dot = NULL;
	char	*ext = NULL;

	if (filename == NULL)
	{
		ESP_LOGE(TAG, "Wrong path. Provide a file, not a directory: %s", path);
		return (NULL);
	}
	dot = strrchr(filename, '.');
	if (dot == NULL || *(dot + 1) == '\0')
	{
		ESP_LOGE(TAG, "Wrong format. '.mp3' expected: %s", path);
		return (NULL);
	}
	ext = dot + 1;
	if (strcmp(ext, "mp3"))
	{
		ESP_LOGE(TAG, "Wrong format. '.mp3' expected: %s", path);
		return (NULL);
	}
	return (filename + 1);
}

void	wait_for_command(char *path, size_t size)
{
	size_t	index = 0;
	uint8_t	c;
	int		len = 0;

	while (1)
	{
		len = uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY);
		if (len <= 0)
			continue ;
		if (c == '\n' || c == '\r')
		{
			if (index > 0)
				break ;
			continue ;
		}
		if (index < size - 1)
			path[index++] = (char)c;
	}
	path[index] = '\0';
}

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
	ESP_LOGI(TAG, "Listing contents inside %s...", SD_PATH);
	while ((entry = readdir(dir)) != NULL)
		printf("Found: %s\n", entry->d_name);
	closedir(dir);
	return (0);
}

int rm_files(void)
{
	DIR				*dir;
	struct dirent	*entry;
	char			filepath[512];
	struct stat 	st;

	while (1)
	{
		dir = opendir(SD_PATH);
		if (!dir)
		{
			ESP_LOGE(TAG, "Cannot open SD directory");
			return (1);
		}
		while ((entry = readdir(dir)) != NULL)
		{
			if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, ".."))
				continue ;
			snprintf(filepath, sizeof(filepath), "%s/%s", SD_PATH, entry->d_name);
			if (stat(filepath, &st) != 0)
			{
				ESP_LOGE(TAG, "Cannot access: %s", filepath);
				continue ;
			}
			if (S_ISDIR(st.st_mode))
			{
				ESP_LOGI(TAG, "Skipping directory: %s", filepath);
				continue ;
			}
			ESP_LOGI(TAG, "Removing: %s...", filepath);
			if (unlink(filepath) != 0)
			{
				ESP_LOGE(TAG, "Failed to delete %s: errno=%d", filepath, errno);
				closedir(dir);
				return (1);
			}
			ESP_LOGI(TAG, "File deleted successfully");
		}
		closedir(dir);
		return (0);
	}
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

void	log_capacity()
{
	ESP_LOGI(TAG, "Internal heap total: %u bytes",
		(unsigned)heap_caps_get_total_size(MALLOC_CAP_INTERNAL));
	ESP_LOGI(TAG, "Internal heap free: %u bytes",
		(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
	ESP_LOGI(TAG, "PSRAM total: %u bytes",
		(unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));
}

void	app_main(void)
{
	char	cmd[256];
	char 	path[256];
	char	*fname = NULL;
	char	dest[256];
	size_t	size = 0;

	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	log_capacity();
	if (mount_card())
		return ;
	if (test_card())
		return;
	while (1)
	{
		ESP_LOGI(TAG, "Options: format [f], write music files [w]. Waiting for command...");
		wait_for_command(cmd, sizeof(cmd));
		if (strcmp(cmd, "f") != 0 && strcmp(cmd, "w"))
			continue ;
		if (strcmp(cmd, "f") == 0)
		{
			uart_write_bytes(UART_NUM_0, "DONE\n", 5);
			if (rm_files())
				return ;
		}
		else if (strcmp(cmd, "w") == 0)
		{
			uart_write_bytes(UART_NUM_0, "WRITE\n", 6);
			ESP_LOGI(TAG, "Waiting for path...");
			wait_for_command(path, sizeof(path));
			ESP_LOGI(TAG, "Received path: %s", path);
			fname = get_filename(path);
			if (!fname)
			{
				uart_write_bytes(UART_NUM_0, "REJECT\n", 7);
				continue ;
			}
			uart_write_bytes(UART_NUM_0, "READY\n", 6);
			snprintf(dest, sizeof(dest), "%s/%s", SD_PATH, fname);
			if (wait_for_file_size(&size))
			{
				ESP_LOGE(TAG, "Invalid file size");
				continue ;
			}
			ESP_LOGI(TAG, "File size: %zu bytes", size);
			if (receive_file(dest, size))
				continue ;
			ESP_LOGI(TAG, "Received file: %s, storing at: %s", fname, dest);
			uart_write_bytes(UART_NUM_0, "DONE\n", 5);
		}
	}
}
