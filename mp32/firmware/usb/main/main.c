#include "usb.h"

const char *TAG = "MP32_USB_COMM";
const char *SD_PATH = "/sdcard";

void	read_and_free_list(char **list)
{
	char	*str;
	int		bytes = 0;
	int		i;
	int		j;
	int		n;

	i = 0;
	while (list[i] != NULL)
		bytes += strlen(list[i++]);
	str = malloc(sizeof(char) * (bytes + 1));
	n = 0;
	i = 0;
	while (list[i] != NULL)
	{
		j = 0;
		while (list[i][j])
		{
			str[n] = list[i][j];
			n++;
			j++;
		}
		i++;
	}
	str[n] = '\0';
	uart_write_bytes(UART_NUM_0, "LIST\n", 5);
	sleep(0.2);
	uart_write_bytes(UART_NUM_0, str, strlen(str));
	free(str);
	i = 0;
	while (list[i] != NULL)
		free(list[i++]);
	free(list);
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

int    select_cmd(char *cmd)
{
	char    path[256];
	char    *fname = NULL;
	char    dest[256];
	size_t  size = 0;
	char	**list;

	if (strcmp(cmd, "l") == 0)
	{
		list = list_files();
		if (!list)
			return (1);
		read_and_free_list(list);
	}
	else if (strcmp(cmd, "f") == 0)
	{
		uart_write_bytes(UART_NUM_0, "DONE\n", 5);
		if (rm_files())
			return (1);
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
			return (1) ;
		}
		uart_write_bytes(UART_NUM_0, "READY\n", 6);
		snprintf(dest, sizeof(dest), "%s/%s", SD_PATH, fname);
		if (wait_for_file_size(&size))
		{
			ESP_LOGE(TAG, "Invalid file size");
			return (1) ;
		}
		ESP_LOGI(TAG, "File size: %zu bytes", size);
		if (receive_file(dest, size))
			return (1) ;
		ESP_LOGI(TAG, "Received file: %s, storing at: %s", fname, dest);
		uart_write_bytes(UART_NUM_0, "DONE\n", 5);
	}
	return (0);
}

int	connect(void)
{
	char	req[126];
	
	wait_for_command(req, sizeof(req));
	if (strcmp("CONNECT\n", req) == 0)
	{
		uart_write_bytes(UART_NUM_0, "ACCEPT\n", 7);
		return (0);
	}
	return (1);
}

void	app_main(void)
{
	char	cmd[256];
	char	*res;

	ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
	log_capacity();
	if (mount_card())
		return ;
	if (test_card())
		return;
	if (!list_files())
		return ;
	ESP_LOGI(TAG, "SD mounting and USB testing ready.");
/*	
	##	Monitor shuts down and 3rd party apps take over the USB communication, 
	##	so no LOGS from here onwards. 
*/
	while (connect() != 0)
		continue ;
	while (1)
	{
		uart_write_bytes(UART_NUM_0, "LOG\n", 4);
		res = "Options: list files [l], format [f], write mp3 files [w]. Waiting for command...\n";
		uart_write_bytes(UART_NUM_0, res, strlen(res));
		wait_for_command(cmd, sizeof(cmd));
		if (strcmp(cmd, "f") != 0 && strcmp(cmd, "w") != 0 && strcmp(cmd, "l") != 0)
			continue ;
		if (select_cmd(cmd))
			continue ;
	}
}
