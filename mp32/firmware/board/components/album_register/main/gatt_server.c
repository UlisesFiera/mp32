#include "album_register.h"

#define GATTS_SERVICE_UUID       0x00FF
#define GATTS_CHAR_UUID          0xFF01

#define GATTS_NUM_HANDLE         4
#define GATTS_APP_ID             0

const char              *TAG = "GATT_SERVER";

static uint16_t         service_handle;
static uint16_t         char_handle;

static esp_gatt_if_t    gatts_interface = ESP_GATT_IF_NONE;

static bool             service_started;

static void	handle_metadata_read(esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
    const char	*metadata = metadata_get();
	size_t		metadata_length;

    if (metadata == NULL)
    {
        ESP_LOGW(TAG, "No metadata available");
        return ;
    }
    ESP_LOGI(TAG, "Metadata read requested");
	metadata_length = strlen(metadata);
	if (param->read.offset > metadata_length)
	{
		ESP_LOGW(TAG, "Invalid metadata read offset");
		return ;
	}
}

static esp_err_t	start_gatt_service(void)
{
	return (esp_ble_gatts_start_service(service_handle));
}

/*
	ESP_GATT_PERM_READ: Clients can read the characteristic.
	ESP_GATT_CHAR_PROP_BIT_READ: Advertises the READ capability.
	ESP_GATT_RSP_BY_APP: We will handle read requests ourselves rather than letting Bluedroid automatically return the stored value.
	initial_value: Provides an initial placeholder.
*/
static esp_err_t	add_metadata_characteristic(void)
{
	esp_bt_uuid_t		char_uuid = 
	{
		.len = ESP_UUID_LEN_16,
		.uuid.uuid16 = GATTS_CHAR_UUID
	};
	static uint8_t		initial_value[] = "{}";
	esp_attr_value_t	char_value = 
	{
		.attr_max_len = ESP_GATT_MAX_ATTR_LEN,
		.attr_len = sizeof(initial_value) - 1,
		.attr_value = initial_value
	};
	esp_attr_control_t	char_control = 
	{
		.auto_rsp = ESP_GATT_RSP_BY_APP
	};

	return (esp_ble_gatts_add_char(
		service_handle,
		&char_uuid,
		ESP_GATT_PERM_READ,
		ESP_GATT_CHAR_PROP_BIT_READ,
		&char_value,
		&char_control
	));
}

/*
	is_primary: Declares this as a primary service.
	inst_id: Identifies this service instance.
	uuid.len: Specifies a 16-bit UUID.
	uuid.uuid.uuid16: Assigns our service UUID.
	GATTS_NUM_HANDLE: Reserves the required attribute handles.
*/
static esp_err_t	create_gatt_service(void)
{
	esp_gatt_srvc_id_t	service_id = {0};

	service_id.is_primary = true;
	service_id.id.inst_id = 0;
	service_id.id.uuid.len = ESP_UUID_LEN_16;
	service_id.id.uuid.uuid.uuid16 = GATTS_SERVICE_UUID;
	return (esp_ble_gatts_create_service(
		gatts_interface,
		&service_id,
		GATTS_NUM_HANDLE
	));
}

/*
	Through asynchronous callbacks, it:
		1. Registers the GATT event as an application and creates a service
		2. Service is created, adds a characteristic
		3. Characteristic added; starts a service
*/
static void gatts_callback(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
	ESP_LOGI(TAG, "GATT event received: %d", event);
	switch (event)
	{
		case ESP_GATTS_REG_EVT:
			if (param->reg.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT application registration failed");
				break ;
			}
			gatts_interface = gatts_if;
			ESP_LOGI(TAG, "GATT application registered");
			create_gatt_service();
			break ;
		case ESP_GATTS_CREATE_EVT:
			if (param->create.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT service creation failed");
				break ;
			}
			service_handle = param->create.service_handle;
			ESP_LOGI(TAG, "GATT service created, handle: %d", service_handle);
			add_metadata_characteristic();
			break ;
		case ESP_GATTS_START_EVT:
			if (param->start.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT service startup failed");
				break ;
			}
			service_started = true;
			ESP_LOGI(TAG, "GATT service started");
			break ;
		case ESP_GATTS_ADD_CHAR_EVT:
			if (param->add_char.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "Metadata characteristic creation failed");
				break ;
			}
			char_handle = param->add_char.attr_handle;
			ESP_LOGI(TAG, "Metadata characteristic created, handle: %d", char_handle);
			start_gatt_service();
			break ;
		case ESP_GATTS_READ_EVT:
			ESP_LOGI(TAG, "Metadata read requested");
			break ;
		default:
			break ;
	}
}

// Create a BLE GATT app once the event has been registered and assign it to our app id
static esp_err_t	register_gatts_application(void)
{
	return (esp_ble_gatts_app_register(GATTS_APP_ID));
}

// Assign a custom function to be triggered whenever a BLE event (callback) is received
static esp_err_t    register_gatts_callback(void)
{
	return (esp_ble_gatts_register_callback(gatts_callback));
}

/*
	1. Register the callback implementations that will be triggered on future GATT events.
	2. Register the application to our APP_ID
*/
esp_err_t   gatt_server_init(void)
{
	esp_err_t	err;

	ESP_LOGI(TAG, "Initializing GATT server");
	err = register_gatts_callback();
	if (err != ESP_OK)
		return (err);
	err = register_gatts_application();
	if (err != ESP_OK)
		return (err);
	return (ESP_OK);
}

esp_err_t   gatt_server_deinit(void)
{
	ESP_LOGI(TAG, "Deinitializing GATT server");
	return (ESP_OK);
}
