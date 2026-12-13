#include "album_register.h"

const char *TAG = "GATT_SERVER";

esp_err_t gatt_server_init(void)
{
    ESP_LOGI(TAG, "Initializing GATT server");
    return (ESP_OK);
}

esp_err_t gatt_server_deinit(void)
{
    ESP_LOGI(TAG, "Deinitializing GATT server");
    return (ESP_OK);
}
