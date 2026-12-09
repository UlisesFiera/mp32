#include "usb.h"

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

char	*get_filename(char *path, char *message)
{
	char	*filename = strrchr(path, '/');
	char	*dot = NULL;
	char	*ext = NULL;

	if (filename == NULL)
	{
		snprintf(message, MSG_SIZE, "Wrong path. Provide a file, not a directory: %s", path);
		return (NULL);
	}
	dot = strrchr(filename, '.');
	if (dot == NULL || *(dot + 1) == '\0')
	{
		snprintf(message, MSG_SIZE, "Wrong file. '.mp3' expected: %s", path);
		return (NULL);
	}
	ext = dot + 1;
	if (strcmp(ext, "mp3"))
	{
		snprintf(message, MSG_SIZE, "Wrong file. '.mp3' expected: %s", path);
		return (NULL);
	}
	return (filename + 1);
}
