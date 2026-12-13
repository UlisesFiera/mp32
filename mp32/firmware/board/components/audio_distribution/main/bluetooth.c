#include "audio_distribution.h"

#define BT_CONNECT_TIMEOUT      	20000

/* SD card SPI pins (see project README pin map) */
#define SD_MOUNT_POINT          	"/sdcard"
#define SD_PIN_CS               	5
#define SD_PIN_MOSI             	23
#define SD_PIN_MISO             	19
#define SD_PIN_SCLK             	18
#define SD_SPI_HOST             	SPI3_HOST          /* VSPI */

/* ---- Playback control ---- */

/* Button: GPIO32, active-low (pressed = grounded), internal pull-up */
#define BTN_GPIO            		GPIO_NUM_32
#define BTN_POLL_MS         		10
#define CLICK_WINDOW_MS     		350
#define LONG_PRESS_MS       		2000

/* Pipeline handles moved to file scope so the control functions and the 
button task can reach them. */
static audio_pipeline_handle_t		pipeline;
static audio_element_handle_t 		fatfs_stream_reader;
static audio_element_handle_t 		mp3_decoder;
static audio_element_handle_t 		bt_stream_writer;

/* SD card playlist */
static playlist_operator_handle_t 	sdcard_list_handle = NULL;

/* Protects track switching (button task vs. auto-advance in the main loop) */
static SemaphoreHandle_t			track_mutex = NULL;

typedef uint8_t esp_peer_bdname_t[ESP_BT_GAP_MAX_BDNAME_LEN + 1];

static const char					*TAG = "MP32_A2DP_SOURCE";
static esp_peer_bdname_t			remote_bt_device_name;
static bool 						device_found = false;
static esp_bd_addr_t 				remote_bd_addr = {0};

static audio_event_iface_handle_t	evt;
static esp_periph_set_handle_t		set;
static esp_periph_handle_t			bt_periph;

static void	cleanup(void)
{
	esp_periph_set_destroy(set);
	esp_bluedroid_disable();
	esp_bluedroid_deinit();
	esp_bt_controller_disable();
	esp_bt_controller_deinit();
	esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
}

static void	stop(void)
{
	ESP_LOGI(TAG, "Stop bluetooth peripheral");
	esp_periph_set_stop_all(set);
}

static void	bluetooth_launch(void)
{
	esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
#if (ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(4, 0, 0))
	esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
#else
	esp_bt_gap_set_scan_mode(ESP_BT_SCAN_MODE_CONNECTABLE_DISCOVERABLE);
#endif
}

static char *bda2str(esp_bd_addr_t bda, char *str, size_t size)
{
	if (bda == NULL || str == NULL || size < 18) {
		return NULL;
	}

	uint8_t *p = bda;
	sprintf(str, "%02x:%02x:%02x:%02x:%02x:%02x",
			p[0], p[1], p[2], p[3], p[4], p[5]);
	return str;
}

static bool get_name_from_eir(uint8_t *eir, uint8_t *bdname, uint8_t *bdname_len)
{
	uint8_t *rmt_bdname = NULL;
	uint8_t rmt_bdname_len = 0;

	if (!eir) {
		return false;
	}

	rmt_bdname = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_CMPL_LOCAL_NAME, &rmt_bdname_len);
	if (!rmt_bdname) {
		rmt_bdname = esp_bt_gap_resolve_eir_data(eir, ESP_BT_EIR_TYPE_SHORT_LOCAL_NAME, &rmt_bdname_len);
	}

	if (rmt_bdname) {
		if (rmt_bdname_len > ESP_BT_GAP_MAX_BDNAME_LEN) {
			rmt_bdname_len = ESP_BT_GAP_MAX_BDNAME_LEN;
		}

		if (bdname) {
			memcpy(bdname, rmt_bdname, rmt_bdname_len);
			bdname[rmt_bdname_len] = '\0';
		}
		if (bdname_len) {
			*bdname_len = rmt_bdname_len;
		}
		return true;
	}

	return false;
}

static void filter_inquiry_scan_result(esp_bt_gap_cb_param_t *param)
{
	char bda_str[18];
	uint32_t cod = 0;
	int32_t rssi = -129; /* invalid value */
	uint8_t *eir = NULL;
	esp_peer_bdname_t peer_bdname;
	esp_bt_gap_dev_prop_t *p;

	ESP_LOGI(TAG, "Scanned device: %s", bda2str(param->disc_res.bda, bda_str, 18));
	for (int i = 0; i < param->disc_res.num_prop; i++) {
		p = param->disc_res.prop + i;
		switch (p->type) {
			case ESP_BT_GAP_DEV_PROP_COD:
				cod = *(uint32_t *)(p->val);
				ESP_LOGI(TAG, "--Class of Device: 0x%" PRIx32, cod);
				break;
			case ESP_BT_GAP_DEV_PROP_RSSI:
				rssi = *(int8_t *)(p->val);
				ESP_LOGI(TAG, "--RSSI: %" PRId32, rssi);
				break;
			case ESP_BT_GAP_DEV_PROP_EIR:
				eir = (uint8_t *)(p->val);
				get_name_from_eir(eir, (uint8_t *)&peer_bdname, NULL);
				ESP_LOGI(TAG, "--Name: %s", peer_bdname);
				break;
			case ESP_BT_GAP_DEV_PROP_BDNAME:
			default:
				break;
		}
	}

	ESP_LOGI(TAG, "need device name %s", (uint8_t *)remote_bt_device_name);
	/* search for device named remote_bt_device_name in its extended inquiry response */
	if (eir) {
		get_name_from_eir(eir, (uint8_t *)&peer_bdname, NULL);
		if (strcmp((char *)peer_bdname, (char *)remote_bt_device_name) != 0) {
			return;
		}

		ESP_LOGI(TAG, "Found a target device, address %s, name %s", bda_str, (uint8_t *)peer_bdname);
		device_found = true;
		memcpy(&remote_bd_addr, param->disc_res.bda, ESP_BD_ADDR_LEN);
		ESP_LOGI(TAG, "Cancel device discovery ...");
		esp_bt_gap_cancel_discovery();
	}
}

static void bt_app_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param)
{
	switch (event) {
		case ESP_BT_GAP_DISC_RES_EVT:
			filter_inquiry_scan_result(param);
			break;
		case ESP_BT_GAP_DISC_STATE_CHANGED_EVT:
			if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STOPPED) {
				if (device_found) {
					ESP_LOGI(TAG, "Device discovery stopped.");
					ESP_LOGI(TAG, "a2dp connecting to peer: %s", remote_bt_device_name);
					device_found = false;
					esp_a2d_source_connect(remote_bd_addr);
				} else {
					/* not discovered, continue to discover */
					ESP_LOGI(TAG, "Device discovery failed, continue to discover...");
					esp_bt_gap_start_discovery(ESP_BT_INQ_MODE_GENERAL_INQUIRY, 10, 0);
				}
			} else if (param->disc_st_chg.state == ESP_BT_GAP_DISCOVERY_STARTED) {
				ESP_LOGI(TAG, "Discovery started.");
			}
			break;
		case ESP_BT_GAP_PIN_REQ_EVT:
			ESP_LOGI(TAG, "ESP_BT_GAP_PIN_REQ_EVT min_16_digit:%d", param->pin_req.min_16_digit);
			if (param->pin_req.min_16_digit) {
				ESP_LOGI(TAG, "Input pin code: 0000 0000 0000 0000");
				esp_bt_pin_code_t pin_code = {0};
				esp_bt_gap_pin_reply(param->pin_req.bda, true, 16, pin_code);
			} else {
				esp_bt_pin_code_t pin_code = {'1', '2', '3', '4'};
				esp_bt_gap_pin_reply(param->pin_req.bda, true, 4, pin_code);
			}
			break;
		default:
			break;
	}
}

static void	bluetooth_config(esp_bt_controller_config_t	bt_cfg, esp_bt_pin_type_t pin_type, esp_bt_pin_code_t pin_code)
{
	//ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_BLE));
	ESP_ERROR_CHECK(esp_bt_controller_init(&bt_cfg));
	ESP_ERROR_CHECK(esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT));
	ESP_ERROR_CHECK(esp_bluedroid_init());
	ESP_ERROR_CHECK(esp_bluedroid_enable());
	esp_bt_gap_set_device_name("MP32");
	esp_bt_gap_set_pin(pin_type, 4, pin_code);
}

static void	bluetooth_setup(void)
{
	audio_pipeline_cfg_t 		pipeline_cfg = DEFAULT_AUDIO_PIPELINE_CONFIG();;
	fatfs_stream_cfg_t 			fatfs_cfg = FATFS_STREAM_CFG_DEFAULT();
	mp3_decoder_cfg_t			mp3_cfg = DEFAULT_MP3_DECODER_CONFIG();
	esp_bt_controller_config_t	bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
	esp_bt_pin_type_t 			pin_type;
	esp_bt_pin_code_t 			pin_code = {'1', '2', '3', '4'};
	const char					*remote_name = "MacBook Pro de Ulises"; // or CONFIG_BT_REMOTE_NAME
	a2dp_stream_config_t		a2dp_config = 
	{
		.type = AUDIO_STREAM_WRITER,
		.user_callback = {0},
	};

	pin_type = ESP_BT_PIN_TYPE_FIXED;
	bluetooth_config(bt_cfg, pin_type, pin_code);

	// Asyncronous function that loops the BT discovery
	esp_bt_gap_register_callback(bt_app_gap_cb);

	if (remote_name)
		memcpy(&remote_bt_device_name, remote_name, strlen(remote_name) + 1);
	else
		memcpy(&remote_bt_device_name, "ESP_SINK_STREAM_DEMO", ESP_BT_GAP_MAX_BDNAME_LEN);
	bluetooth_launch();
}

static void	init_periph(void)
{
	esp_periph_config_t	periph_cfg = DEFAULT_ESP_PERIPH_SET_CONFIG();

	ESP_LOGI(TAG, "Initialize peripherals (Bluetooth)");
	set = esp_periph_set_init(&periph_cfg);
}

void	bluetooth_init(void)
{
	esp_err_t   			err = nvs_flash_init();
	audio_event_iface_cfg_t	evt_cfg = AUDIO_EVENT_IFACE_DEFAULT_CFG();

	esp_log_level_set("*", ESP_LOG_WARN);
    esp_log_level_set(TAG, ESP_LOG_INFO);
	if (err == ESP_ERR_NVS_NO_FREE_PAGES) 
	{
		ESP_ERROR_CHECK(nvs_flash_erase());
		err = nvs_flash_init();
	}
	init_periph();
	bluetooth_setup();
}
