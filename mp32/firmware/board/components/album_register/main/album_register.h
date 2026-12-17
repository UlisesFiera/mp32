#ifndef ALBUM_REGISTER_H
# define ALBUM_REGISTER_H

# include "esp_err.h"
# include "esp_log.h"
# include "esp_gatts_api.h"
# include "esp_gatt_common_api.h"
# include "esp_gap_ble_api.h"

# include <stddef.h>
# include <stdlib.h>
# include <string.h>

esp_err_t   album_register_init(void);
esp_err_t   album_register_deinit(void);

esp_err_t   gatt_server_init(void);
esp_err_t   gatt_server_deinit(void);

esp_err_t   metadata_init(void);
esp_err_t   metadata_set(const char *json);
const char  *metadata_get(void);

# endif
