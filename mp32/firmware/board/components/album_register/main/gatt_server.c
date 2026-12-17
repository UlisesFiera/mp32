#include "album_register.h"

#define GATTS_SERVICE_UUID		0x00FF
#define GATTS_CHAR_UUID			0xFF01

#define GATTS_NUM_HANDLE		4
#define GATTS_APP_ID			0

static bool	deinitializing;

static const char	*TAG = "GATT_SERVER";

static uint16_t				service_handle;
static bool					service_started;
static uint16_t				char_handle;
static esp_gatt_if_t		gatts_interface = ESP_GATT_IF_NONE;

static uint16_t				connection_id;
static bool					client_connected;
static uint16_t				client_mtu = 23;

static uint8_t				service_uuid[16] =
{
	0xFB, 0x34, 0x9B, 0x5F,
	0x80, 0x00, 0x00, 0x80,
	0x00, 0x10, 0x00, 0x00,
	0xFF, 0x00, 0x00, 0x00
};

static esp_ble_adv_data_t	advertising_data =
{
	.set_scan_rsp = false,
	.include_name = true,
	.include_txpower = true,
	.service_uuid_len = sizeof(service_uuid),
	.p_service_uuid = service_uuid,
	.flag = ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT
};

static esp_ble_adv_params_t	advertising_parameters =
{
	.adv_int_min = 0x20,
	.adv_int_max = 0x40,
	.adv_type = ADV_TYPE_IND,
	.own_addr_type = BLE_ADDR_TYPE_PUBLIC,
	.channel_map = ADV_CHNL_ALL,
	.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY
};

static esp_err_t	start_ble_advertising(void)
{
	if (deinitializing)
		return (ESP_ERR_INVALID_STATE);
	return (esp_ble_gap_start_advertising(&advertising_parameters));
}

static esp_err_t	configure_advertising_data(void)
{
	return (esp_ble_gap_config_adv_data(&advertising_data));
}

static void	gap_callback(esp_gap_ble_cb_event_t event,
		esp_ble_gap_cb_param_t *param)
{
	esp_err_t	err;

	ESP_LOGI(TAG, "GAP event received: %d", event);
	switch (event)
	{
		case ESP_GAP_BLE_ADV_DATA_SET_COMPLETE_EVT:
			if (param->adv_data_cmpl.status != ESP_BT_STATUS_SUCCESS)
			{
				ESP_LOGE(TAG, "Advertising data configuration failed");
				break ;
			}
			ESP_LOGI(TAG, "Advertising data configured");
			err = start_ble_advertising();
			if (err != ESP_OK)
				ESP_LOGE(TAG, "Could not start advertising: %s",
					esp_err_to_name(err));
			break ;
		case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
			if (param->adv_start_cmpl.status != ESP_BT_STATUS_SUCCESS)
			{
				ESP_LOGE(TAG, "Advertising startup failed");
				break ;
			}
			ESP_LOGI(TAG, "BLE advertising started");
			break ;
		default:
			break ;
	}
}

static esp_err_t	register_gap_callback(void)
{
	esp_err_t	err;

	err = esp_ble_gap_register_callback(gap_callback);
	if (err != ESP_OK)
		ESP_LOGE(TAG, "Failed to register GAP callback: %s",
			esp_err_to_name(err));
	else
		ESP_LOGI(TAG, "GAP callback registered");
	return (err);
}

static void	handle_metadata_read(esp_gatt_if_t gatts_if,
		esp_ble_gatts_cb_param_t *param)
{
	const char		*metadata;
	size_t			metadata_length;
	esp_gatt_rsp_t	response = {0};
	uint16_t		mtu;
	size_t			remaining;
	size_t			chunk_length;
	esp_err_t		err;

	if (deinitializing)
	{
		ESP_LOGE(TAG, "Ignoring read request during deinitialization");
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_ERR_UNLIKELY, NULL);
		return ;
	}
	if (param->read.handle != char_handle)
	{
		ESP_LOGE(TAG, "Read request for unknown handle");
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_INVALID_HANDLE, NULL);
		return ;
	}
	if (!client_connected || param->read.conn_id != connection_id)
	{
		ESP_LOGE(TAG, "Read request from unknown connection");
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_ERR_UNLIKELY, NULL);
		return ;
	}
	metadata = metadata_get();
	if (metadata == NULL)
	{
		ESP_LOGE(TAG, "No metadata available");
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_ERR_UNLIKELY, NULL);
		return ;
	}
	metadata_length = strlen(metadata);
	if (param->read.offset > metadata_length)
	{
		ESP_LOGE(TAG, "Invalid metadata read offset: %d",
			param->read.offset);
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_INVALID_OFFSET, NULL);
		return ;
	}
	if (metadata_length == 0)
	{
		ESP_LOGE(TAG, "Metadata is empty");
		response.attr_value.handle = param->read.handle;
		response.attr_value.offset = 0;
		response.attr_value.len = 0;
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_OK, &response);
		return ;
	}
	mtu = client_mtu;
	if (mtu <= 1)
	{
		ESP_LOGE(TAG, "Invalid connection MTU: %u", mtu);
		esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
			param->read.trans_id, ESP_GATT_ERR_UNLIKELY, NULL);
		return ;
	}
	remaining = metadata_length - param->read.offset;
	chunk_length = remaining;
	if (chunk_length > mtu - 1)
		chunk_length = mtu - 1;
	if (chunk_length > sizeof(response.attr_value.value))
		chunk_length = sizeof(response.attr_value.value);
	response.attr_value.handle = param->read.handle;
	response.attr_value.offset = param->read.offset;
	response.attr_value.len = chunk_length;
	memcpy(response.attr_value.value,
		metadata + param->read.offset, chunk_length);
	err = esp_ble_gatts_send_response(gatts_if, param->read.conn_id,
		param->read.trans_id, ESP_GATT_OK, &response);
	if (err != ESP_OK)
		ESP_LOGE(TAG, "Failed to send metadata response: %s",
			esp_err_to_name(err));
}

static esp_err_t	start_gatt_service(void)
{
	return (esp_ble_gatts_start_service(service_handle));
}

/*
	ESP_GATT_PERM_READ: Clients can read the characteristic.
	ESP_GATT_CHAR_PROP_BIT_READ: Advertises the READ capability.
	ESP_GATT_RSP_BY_APP: Read requests are handled by this application.
	initial_value: Provides an initial placeholder.
*/
static esp_err_t	add_metadata_characteristic(void)
{
	esp_bt_uuid_t	char_uuid =
	{
		.len = ESP_UUID_LEN_16,
		.uuid.uuid16 = GATTS_CHAR_UUID
	};
	static uint8_t	initial_value[] = "{}";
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

	return (esp_ble_gatts_add_char(service_handle, &char_uuid,
		ESP_GATT_PERM_READ, ESP_GATT_CHAR_PROP_BIT_READ,
		&char_value, &char_control));
}

static esp_err_t	create_gatt_service(void)
{
	esp_gatt_srvc_id_t	service_id = {0};

	service_id.is_primary = true;
	service_id.id.inst_id = 0;
	service_id.id.uuid.len = ESP_UUID_LEN_16;
	service_id.id.uuid.uuid.uuid16 = GATTS_SERVICE_UUID;
	return (esp_ble_gatts_create_service(gatts_interface,
		&service_id, GATTS_NUM_HANDLE));
}

static void	gatts_callback(esp_gatts_cb_event_t event,
		esp_gatt_if_t gatts_if, esp_ble_gatts_cb_param_t *param)
{
	esp_err_t	err;

	ESP_LOGI(TAG, "GATT event received: %d", event);
	switch (event)
	{
		case ESP_GATTS_CONNECT_EVT:
			connection_id = param->connect.conn_id;
			client_connected = true;
			ESP_LOGI(TAG, "Client connected: " ESP_BD_ADDR_STR,
				ESP_BD_ADDR_HEX(param->connect.remote_bda));
			break ;
		case ESP_GATTS_MTU_EVT:
			client_mtu = param->mtu.mtu;
			ESP_LOGI(TAG, "Negotiated MTU: %d", client_mtu);
			break ;
		case ESP_GATTS_REG_EVT:
			if (param->reg.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT application registration failed");
				break ;
			}
			gatts_interface = gatts_if;
			ESP_LOGI(TAG, "GATT application registered");
			err = create_gatt_service();
			if (err != ESP_OK)
				ESP_LOGE(TAG, "Failed to create GATT service: %s",
					esp_err_to_name(err));
			break ;
		case ESP_GATTS_CREATE_EVT:
			if (param->create.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT service creation failed");
				break ;
			}
			service_handle = param->create.service_handle;
			ESP_LOGI(TAG, "GATT service created, handle: %d",
				service_handle);
			err = add_metadata_characteristic();
			if (err != ESP_OK)
				ESP_LOGE(TAG, "Failed to add metadata characteristic: %s",
					esp_err_to_name(err));
			break ;
		case ESP_GATTS_START_EVT:
			if (param->start.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "GATT service startup failed");
				break ;
			}
			service_started = true;
			ESP_LOGI(TAG, "GATT service started");
			if (!deinitializing)
			{
				err = configure_advertising_data();
				if (err != ESP_OK)
					ESP_LOGE(TAG, "Could not configure advertising data: %s",
						esp_err_to_name(err));
			}
			break ;
		case ESP_GATTS_ADD_CHAR_EVT:
			if (param->add_char.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "Metadata characteristic creation failed");
				break ;
			}
			char_handle = param->add_char.attr_handle;
			ESP_LOGI(TAG, "Metadata characteristic created, handle: %d",
				char_handle);
			err = start_gatt_service();
			if (err != ESP_OK)
				ESP_LOGE(TAG, "Failed to start GATT service: %s",
					esp_err_to_name(err));
			break ;
		case ESP_GATTS_READ_EVT:
			handle_metadata_read(gatts_if, param);
			break ;
		case ESP_GATTS_DISCONNECT_EVT:
			client_connected = false;
			connection_id = 0;
			ESP_LOGI(TAG, "BLE client disconnected");
			if (!deinitializing)
			{
				err = start_ble_advertising();
				if (err != ESP_OK)
					ESP_LOGE(TAG, "Failed to restart advertising: %s",
						esp_err_to_name(err));
			}
			break ;
		case ESP_GATTS_UNREG_EVT:
			ESP_LOGI(TAG, "GATT application unregistered");
			gatts_interface = ESP_GATT_IF_NONE;
			service_handle = 0;
			char_handle = 0;
			service_started = false;
			deinitializing = false;
			break ;
		case ESP_GATTS_STOP_EVT:
			if (param->stop.status != ESP_GATT_OK)
			{
				ESP_LOGE(TAG, "Failed to stop GATT service: %d",
					param->stop.status);
				break ;
			}
			ESP_LOGI(TAG, "GATT service stopped");
			if (gatts_interface != ESP_GATT_IF_NONE)
			{
				err = esp_ble_gatts_app_unregister(gatts_interface);
				if (err != ESP_OK)
					ESP_LOGE(TAG, "Failed to unregister GATT application: %s",
						esp_err_to_name(err));
			}
			break ;
		default:
			break ;
	}
}

static esp_err_t	register_gatts_application(void)
{
	return (esp_ble_gatts_app_register(GATTS_APP_ID));
}

static esp_err_t	register_gatts_callback(void)
{
	return (esp_ble_gatts_register_callback(gatts_callback));
}

static esp_err_t	request_mtu_exchange(void)
{
	esp_err_t	err;

	err = esp_ble_gatt_set_local_mtu(517);
	if (err != ESP_OK)
		ESP_LOGE(TAG, "Failed to set local MTU: %s", esp_err_to_name(err));
	else
		ESP_LOGI(TAG, "Local MTU configured: 517");
	return (err);
}

esp_err_t	gatt_server_init(void)
{
	esp_err_t	err;

	if (deinitializing || gatts_interface != ESP_GATT_IF_NONE)
	{
		ESP_LOGE(TAG, "GATT server is already initialized or deinitializing");
		return (ESP_ERR_INVALID_STATE);
	}
	ESP_LOGI(TAG, "Initializing GAP connection");
	err = request_mtu_exchange();
	if (err != ESP_OK)
		return (err);
	err = register_gap_callback();
	if (err != ESP_OK)
		return (err);
	ESP_LOGI(TAG, "Initializing GATT server");
	err = register_gatts_callback();
	if (err != ESP_OK)
		return (err);
	err = register_gatts_application();
	if (err != ESP_OK)
		return (err);
	return (ESP_OK);
}

esp_err_t	gatt_server_deinit(void)
{
	esp_err_t	err;

	deinitializing = true;
	ESP_LOGI(TAG, "Deinitializing GATT server");

	err = esp_ble_gap_stop_advertising();
	if (err != ESP_OK && err != ESP_ERR_INVALID_STATE)
	{
		ESP_LOGE(TAG, "Failed to stop advertising: %s",
			esp_err_to_name(err));
		return (err);
	}
	if (service_started)
	{
		err = esp_ble_gatts_stop_service(service_handle);
		if (err != ESP_OK)
		{
			ESP_LOGE(TAG, "Failed to stop GATT service: %s",
				esp_err_to_name(err));
			return (err);
		}
	}
	else if (gatts_interface != ESP_GATT_IF_NONE)
	{
		err = esp_ble_gatts_app_unregister(gatts_interface);
		if (err != ESP_OK)
		{
			ESP_LOGE(TAG, "Failed to unregister GATT application: %s",
				esp_err_to_name(err));
			return (err);
		}
	}
	return (ESP_OK);
}
