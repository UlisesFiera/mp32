#include "audio_distribution.h"

#define BT_DEVICE_NAME	"MP32"
#define BT_PIN_CODE		{'1', '2', '3', '4'}

static const char				*TAG = "MP32_BT";
static bool						controller_initialized;
static bool						controller_enabled;
static bool						bluedroid_initialized;
static bool						bluedroid_enabled;
static bool						discovery_requested;
static bool						target_found;
static bool						remote_address_valid;
static char						target_name[ESP_BT_GAP_MAX_BDNAME_LEN + 1];
static esp_bd_addr_t			remote_address;
static esp_periph_set_handle_t	peripheral_set;
static esp_periph_handle_t		bluetooth_peripheral;

static bool	get_name_from_eir(uint8_t *eir, char *name, size_t name_size)
{
	uint8_t	name_length = 0;
	uint8_t	*eir_name;

	if (eir == NULL || name == NULL || name_size == 0)
		return (false);
	eir_name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &name_length);
	if (eir_name == NULL)
		eir_name = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &name_length);
	if (eir_name == NULL)
		return (false);
	if (name_length >= name_size)
		name_length = name_size - 1;
	memcpy(name, eir_name, name_length);
	name[name_length] = '\0';
	return (true);
}

static void	save_remote_address(esp_bt_gap_cb_param_t *param)
{
	memcpy(remote_address, param->disc_res.bda, sizeof(remote_address));
	remote_address_valid = true;
	target_found = true;
}

static void	handle_inquiry_result(esp_bt_gap_cb_param_t *param)
{
	char					discovered_name[ESP_BT_GAP_MAX_BDNAME_LEN + 1] = {0};
	esp_bt_gap_dev_prop_t	*property;
	uint8_t					*eir = NULL;
	int						i;
	esp_err_t 				err;

	for (i = 0; i < param->disc_res.num_prop; i++)
	{
		property = &param->disc_res.prop[i];
		if (property->type == ESP_BT_GAP_DEV_PROP_EIR)
			eir = property->val;
		else if (property->type == ESP_BT_GAP_DEV_PROP_BDNAME)
		{
			size_t name_length = property->len;
			if (name_length >= sizeof(discovered_name))
				name_length = sizeof(discovered_name) - 1;
			memcpy(discovered_name, property->val, name_length);
			discovered_name[name_length] = '\0';
		}
	}
	if (eir != NULL)
		get_name_from_eir(eir, discovered_name, sizeof(discovered_name));
	if (discovered_name[0] == '\0' || strcmp(discovered_name, target_name) != 0)
		return ;
	ESP_LOGI(TAG, "Found audio sink: %s", discovered_name);
	save_remote_address(param);
	err = esp_bt_gap_cancel_discovery();
	if (err != ESP_OK)
		ESP_LOGE(TAG, "Could not cancel discovery: %s", esp_err_to_name(err));
}

static void	connect_to_discovered_sink(void)
{
	esp_err_t err;

	target_found = false;
	discovery_requested = false;
	err = esp_a2d_source_connect(remote_address);
	if (err != ESP_OK)
		ESP_LOGE(TAG, "Could not connect to audio sink: %s", esp_err_to_name(err));
}

static void	restart_sink_discovery(void)
{
	esp_err_t err;

	if (!discovery_requested)
		return ;
	ESP_LOGI(TAG, "Audio sink not found; continuing discovery");
	err = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
	if (err != ESP_OK)
	{
		discovery_requested = false;
		ESP_LOGE(TAG, "Could not restart discovery: %s", esp_err_to_name(err));
	}
}

static void	handle_discovery_stopped(void)
{
	if (target_found)
		connect_to_discovered_sink();
	else
		restart_sink_discovery();
}

static void	handle_pin_request(esp_bt_gap_cb_param_t *param)
{
	esp_bt_pin_code_t	pin_code = BT_PIN_CODE;

	esp_bt_gap_pin_reply(param->pin_req.bda, true, sizeof(pin_code), pin_code);
}

static void	classic_gap_callback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
	switch (event)
	{
	case ESP_BT_GAP_DISC_RES_EVT:
		handle_inquiry_result(param);
		break ;
	case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
		if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED)
			handle_discovery_stopped();
		break ;
	case ESP_BT_GAP_PIN_REQ_EVT:
		handle_pin_request(param);
		break ;
	default:
		break ;
	}
}

static esp_err_t	initialize_nvs(void)
{
	esp_err_t err = nvs_flash_init();

	if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND)
	{
		err = nvs_flash_erase();
		if (err != ESP_OK)
			return (err);
		err = nvs_flash_init();
	}
	return (err);
}

static esp_err_t	initialize_peripherals(void)
{
	esp_periph_config_t	peripheral_config = DEFAULT_ESP_PERIPH_SET_CONFIG();

	peripheral_set = esp_periph_set_init(&peripheral_config);
	if (peripheral_set == NULL)
		return (ESP_ERR_NO_MEM);
	bluetooth_peripheral = bt_create_periph();
	if (bluetooth_peripheral == NULL)
		return (ESP_ERR_NO_MEM);
	return (ESP_OK);
}

static esp_err_t	initialize_controller(void)
{
	esp_bt_controller_config_t	controller_config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
	esp_err_t					err;

	err = esp_bt_controller_init(&controller_config);
	if (err != ESP_OK)
		return (err);
	controller_initialized = true;
	err = esp_bt_controller_enable(ESP_BT_MODE_BTDM);
	if (err != ESP_OK)
		return (err);
	controller_enabled = true;
	return (ESP_OK);
}

static esp_err_t	initialize_bluedroid(void)
{
	esp_err_t err = esp_bluedroid_init();

	if (err != ESP_OK)
		return (err);
	bluedroid_initialized = true;
	err = esp_bluedroid_enable();
	if (err != ESP_OK)
		return err;
	bluedroid_enabled = true;
	return (ESP_OK);
}

static esp_err_t	configure_bluetooth_names(void)
{
	esp_bt_pin_code_t	pin_code = BT_PIN_CODE;
	esp_err_t			err;

	err = esp_bt_gap_set_device_name(BT_DEVICE_NAME);
	if (err != ESP_OK)
		return (err);
	err = esp_ble_gap_set_device_name(BT_DEVICE_NAME);
	if (err != ESP_OK)
		return (err);
	return (esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_FIXED, sizeof(pin_code), pin_code));
}

static esp_err_t	start_bluetooth_peripheral(void)
{
	return (esp_periph_start(peripheral_set, bluetooth_peripheral));
}

esp_err_t	bluetooth_init(void)
{
	esp_err_t err;

	err = initialize_nvs();
	if (err != ESP_OK)
		return (err);
	err = initialize_peripherals();
	if (err != ESP_OK)
		goto fail;
	err = initialize_controller();
	if (err != ESP_OK)
		goto fail;
	err = initialize_bluedroid();
	if (err != ESP_OK)
		goto fail;
	err = esp_bt_gap_register_callback(classic_gap_callback);
	if (err != ESP_OK)
		goto fail;
	err = configure_bluetooth_names();
	if (err != ESP_OK)
		goto fail;
	err = start_bluetooth_peripheral();
	if (err != ESP_OK)
		goto fail;
	ESP_LOGI(TAG, "Bluetooth Classic and BLE stack initialized");
	return (ESP_OK);

fail:
	bluetooth_deinit();
	return (err);
}

esp_err_t	bluetooth_start_audio_sink_discovery(const char *remote_name)
{
	size_t		name_length;
	esp_err_t	err;

	if (!bluedroid_enabled || remote_name == NULL || remote_name[0] == '\0')
		return (ESP_ERR_INVALID_STATE);
	name_length = strlen(remote_name);
	if (name_length > ESP_BT_GAP_MAX_BDNAME_LEN)
		return (ESP_ERR_INVALID_SIZE);
	memcpy(target_name, remote_name, name_length + 1);
	target_found = false;
	discovery_requested = true;
	remote_address_valid = false;
	err = esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
	if (err != ESP_OK)
		discovery_requested = false;
	return (err);
}

void	bluetooth_disconnect_audio_sink(void)
{
	esp_err_t err;

	discovery_requested = false;
	target_found = false;
	if (bluedroid_enabled)
	{
		err = esp_bt_gap_cancel_discovery();
		if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
			ESP_LOGW(TAG, "Could not cancel discovery: %s", esp_err_to_name(err));
	}
	if (!remote_address_valid)
		return ;
	err = esp_a2d_source_disconnect(remote_address);
	if (err != ESP_OK)
		ESP_LOGW(TAG, "Could not disconnect audio sink: %s", esp_err_to_name(err));
	remote_address_valid = false;
}

static esp_err_t	stop_bluetooth_peripherals(void)
{
	esp_err_t err = ESP_OK;

	if (peripheral_set == NULL)
		return (err);
	err = esp_periph_set_stop_all(peripheral_set);
	if (err != ESP_OK)
		ESP_LOGW(TAG, "Could not stop Bluetooth peripherals: %s", esp_err_to_name(err));
	esp_periph_set_destroy(peripheral_set);
	peripheral_set = NULL;
	bluetooth_peripheral = NULL;
	return (err);
}

static esp_err_t	disable_bluedroid(void)
{
	esp_err_t err = ESP_OK;

	if (bluedroid_enabled)
	{
		err = esp_bluedroid_disable();
		if (err == ESP_OK)
			bluedroid_enabled = false;
	}
	if (err == ESP_OK && bluedroid_initialized)
	{
		err = esp_bluedroid_deinit();
		if (err == ESP_OK)
			bluedroid_initialized = false;
	}
	return (err);
}

static esp_err_t	disable_controller(void)
{
	esp_err_t err = ESP_OK;

	if (controller_enabled)
	{
		err = esp_bt_controller_disable();
		if (err == ESP_OK)
			controller_enabled = false;
	}
	if (err == ESP_OK && controller_initialized)
	{
		err = esp_bt_controller_deinit();
		if (err == ESP_OK)
			controller_initialized = false;
	}
	return (err);
}

esp_err_t	bluetooth_deinit(void)
{
	esp_err_t peripheral_err;
	esp_err_t bluedroid_err;
	esp_err_t controller_err;

	bluetooth_disconnect_audio_sink();
	peripheral_err = stop_bluetooth_peripherals();
	bluedroid_err = disable_bluedroid();
	controller_err = disable_controller();
	if (peripheral_err != ESP_OK)
		return (peripheral_err);
	if (bluedroid_err != ESP_OK)
		return (bluedroid_err);
	return (controller_err);
}
