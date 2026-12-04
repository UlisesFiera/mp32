#include "usb.h"

int receive_file(const char *dest, size_t file_size)
{
    FILE	*file;
    uint8_t	buffer[1024];
    size_t	remaining = file_size;
    size_t 	received = 0;
    size_t 	written = 0;
    size_t 	to_read = 0;
    int 	len = 0;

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
            continue;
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

int list_files(void)
{
    DIR             *dir;
    struct dirent   *entry;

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
