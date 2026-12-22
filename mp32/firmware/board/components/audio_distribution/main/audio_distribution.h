#ifndef AUDIO_DISTRIBUTION
# define AUDIO_DISTRIBUTION
 
# include <string.h>
# include <inttypes.h>
# include <stdbool.h>

# include "esp_bt.h"
# include "esp_bt_main.h"
# include "esp_gap_ble_api.h"
# include "esp_a2dp_api.h"
# include "esp_idf_version.h"
# include "esp_log.h"
# include "esp_peripherals.h"
# include "esp_gap_bt_api.h"
 
# include "nvs_flash.h"
# include "sdkconfig.h"
# include "audio_element.h"
# include "audio_pipeline.h"
# include "audio_event_iface.h"
# include "mp3_decoder.h"
# include "a2dp_stream.h"
# include "fatfs_stream.h"
 
# include "esp_vfs_fat.h"
# include "sdmmc_cmd.h"
# include "driver/sdmmc_host.h"
# include "driver/sdspi_host.h"
# include "driver/spi_common.h"

# include "freertos/FreeRTOS.h"
# include "freertos/task.h"
# include "freertos/semphr.h"
# include "esp_timer.h"
# include "driver/gpio.h"
# include "sdcard_list.h"
# include "sdcard_scan.h"
 
esp_err_t	bluetooth_init(void);
esp_err_t	bluetooth_start_audio_sink_discovery(const char *remote_name);
void		bluetooth_disconnect_audio_sink(void);
esp_err_t	bluetooth_deinit(void);
esp_err_t	audio_distribution_start(void);
void		audio_distribution_stop(void);

#endif
