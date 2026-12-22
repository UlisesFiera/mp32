#include "usb.h"

int receive_file(const char *dest, size_t file_size, char *message)
{
	FILE	*file;
	uint8_t	buffer[1024];
	size_t	remaining = file_size;
	size_t 	received = 0;
	size_t 	written = 0;
	size_t 	to_read = 0;
	size_t	chunk_received = 0;
	int 	len = 0;

	file = fopen(dest, "wb");
	if (file == NULL)
	{
		snprintf(message, MSG_SIZE, "Cannot create file: %s", dest);
		return (1);
	}
	while (remaining > 0)
	{
		to_read = (remaining < sizeof(buffer)) ? remaining : sizeof(buffer);
		chunk_received = 0;
		while (chunk_received < to_read)
		{
			len = uart_read_bytes(UART_NUM_0, buffer + chunk_received,
					to_read - chunk_received, portMAX_DELAY);
			if (len > 0)
				chunk_received += (size_t)len;
		}
		received = chunk_received;
		written = fwrite(buffer, 1, received, file);
		if (written != received || fflush(file) != 0)
		{
			snprintf(message, MSG_SIZE, "SD card write failed");
			fclose(file);
			return (1);
		}
		remaining -= received;
		uart_write_bytes(UART_NUM_0, "ACK\n", 4);
	}
	fclose(file);
	snprintf(message, MSG_SIZE, "File stored successfully");
	return (0);
}

char **list_files(char *message)
{
	DIR             *dir;
	struct dirent   *entry;
	char            **list = NULL;
	char            **temp = NULL;
	int             count = 0;
	size_t          len;

	dir = opendir(SD_PATH);
	if (dir == NULL)
	{
		snprintf(message, MSG_SIZE, "Cannot open directory: %s", SD_PATH);
		return (NULL);
	}
	while ((entry = readdir(dir)) != NULL)
	{
		temp = realloc(list, sizeof(char *) * (count + 1));
		if (!temp)
		{
			for (int i = 0; i < count; i++)
				free(list[i]);
			free(list);
			closedir(dir);
			snprintf(message, MSG_SIZE, "Malloc error");
			return (NULL);
		}
		list = temp;
		len = strlen(entry->d_name);
		list[count] = malloc(len + 2);
		if (!list[count])
		{
			for (int i = 0; i < count; i++)
				free(list[i]);
			free(list);
			closedir(dir);
			snprintf(message, MSG_SIZE, "Malloc error");
			return (NULL);
		}
		memcpy(list[count], entry->d_name, len);
		list[count][len] = '\0';
		count++;
		list[count] = NULL;
	}
	closedir(dir);
	return (list);
}

int rm_files(void)
{
	DIR 			*dir;
	struct dirent	*entry;
	char			filepath[512];
	struct stat		st;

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
				continue;
			snprintf(filepath, sizeof(filepath), "%s/%s", SD_PATH, entry->d_name);
			if (stat(filepath, &st) != 0)
			{
				ESP_LOGE(TAG, "Cannot access: %s", filepath);
				continue;
			}
			if (S_ISDIR(st.st_mode))
			{
				ESP_LOGI(TAG, "Skipping directory: %s", filepath);
				continue;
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
