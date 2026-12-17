#include "album_register.h"

static const char *TAG = "REGISTER";

esp_err_t	album_register_init(void)
{
	esp_err_t	err;

	ESP_LOGI(TAG, "Initializing album registration service");
	err = metadata_init();
	ESP_ERROR_CHECK(metadata_set("{\"device\":\"MP32\"}"));
	if (err != ESP_OK) 
	{
		ESP_LOGE(TAG, "Metadata initialization failed");
		return (err);
	}
	err = gatt_server_init();
	if (err != ESP_OK) 
	{
		ESP_LOGE(TAG, "GATT server initialization failed");
		return (err);
	}
	ESP_LOGI(TAG, "Album registration service initialized");
	return (ESP_OK);
}

esp_err_t	album_register_deinit(void)
{
	esp_err_t	err;
	
	ESP_LOGI(TAG, "Deinitializing album registration service");
	err = gatt_server_deinit();
	if (err != ESP_OK)
	{
		ESP_LOGE(TAG, "GATT server deinitialization failed");
		return (err);
	}
	return (ESP_OK);
}
