#include "usb.h"

const char *TAG = "MP32_USB_COMM";
const char *SD_PATH = "/sdcard";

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
	if (list_files())
		return ;
    ESP_LOGI(TAG, "SD mounting and USB testing ready.");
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
