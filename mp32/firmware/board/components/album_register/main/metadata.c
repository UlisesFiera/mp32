#include "album_register.h"

static const char *TAG = "METADATA";
static char *current_metadata = NULL;

esp_err_t   metadata_init(void)
{
    ESP_LOGI(TAG, "Initializing metadata storage");
    current_metadata = NULL;
    return (ESP_OK);
}

esp_err_t   metadata_set(const char *json)
{
    char    *new_metadata; 

    if (json == NULL)
        return (ESP_ERR_INVALID_ARG);
    new_metadata = strdup(json);
    if (new_metadata == NULL)
        return (ESP_ERR_NO_MEM);
    free(current_metadata);
    current_metadata = new_metadata;
    ESP_LOGI(TAG, "Metadata updated: %s", current_metadata);
    return (ESP_OK);
}

const char  *metadata_get(void)
{
    ESP_LOGI(TAG, "Returning metadata: %s",
        current_metadata ? current_metadata : "NULL");
    return (current_metadata);
}
