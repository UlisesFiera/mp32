#ifndef USB_H
# define USB_H

# include <stdio.h>
# include "driver/uart.h"
# include "freertos/FreeRTOS.h"
# include "freertos/task.h"
# include "esp_err.h"
# include "driver/spi_common.h"
# include "driver/sdspi_host.h"
# include "esp_vfs_fat.h"
# include "sdmmc_cmd.h"
# include "esp_err.h"
# include <stdbool.h>
# include "driver/gpio.h"
# include "esp_log.h"
# include <dirent.h>
# include "esp_heap_caps.h"
# include <string.h>
# include <errno.h>

extern const char *TAG;
extern const char *SD_PATH;

int     receive_file(const char *dest, size_t file_size);
char    **list_files(void);
int     rm_files(void);

int     test_card(void);
int     mount_card(void);
void    log_capacity();


#endif