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
# include "cJSON.h"
# include <stdlib.h>
# include <sys/stat.h>
# include <unistd.h>

extern const char   *TAG;
extern const char   *SD_PATH;
extern const int    MSG_SIZE;

typedef struct s_request
{
    int     id;
    char    type[32];
    char    command[64];
    char    data[256];
}   t_request;

typedef struct s_response
{
    int     id;
    char    type[32];
    char    status[32];
    char    message[256];
    char    **data;
    int     data_count;
}   t_response;

int     receive_file(const char *dest, size_t file_size, char *message);
char    **list_files(char *message);
int     rm_files(void);

int     test_card(void);
int     mount_card(void);
void    log_capacity();

int	    put(t_response *response, t_request *request);
int	    list(t_response *response, t_request *request);

int     wait_for_file_size(size_t *file_size);
char	*get_filename(char *path, char *message);

char	*serialize_response(t_response *response);
int     parse_request(const char *buffer, t_request *request);

void	usb_controller(void);

#endif
