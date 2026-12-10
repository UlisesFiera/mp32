/*
* MP32 - A2DP Source firmware.
*
* Reads an MP3 from the micro-SD card, decodes it to PCM (Helix), and
* streams it over Bluetooth Classic as an A2DP Source (SBC).
*
* Based on the official Espressif example:
*   esp-adf/examples/player/pipeline_a2dp_source_stream/main/play_bt_source_example.c
*   (branch release/v2.x)
*
* Adaptations for a bare ESP32-WROOM-32 (no codec board, no PSRAM):
*   1. Removed audio_board_init() + codec chip start (no local audio output).
*   2. SD card mounted directly with esp_vfs_fat_sdspi_mount() on the
*      project's SPI pins (CS=5, MOSI=23, MISO=19, SCLK=18).
*   3. MP3 file URI and remote sink name are configurable via Kconfig.
*/
#include "audio_distribution.h"

#define BT_CONNECT_TIMEOUT      20000

/* SD card SPI pins (see project README pin map) */
#define SD_MOUNT_POINT          "/sdcard"
#define SD_PIN_CS               5
#define SD_PIN_MOSI             23
#define SD_PIN_MISO             19
#define SD_PIN_SCLK             18
#define SD_SPI_HOST             SPI3_HOST          /* VSPI */

/* ---- Playback control ---- */

/* Button: GPIO32, active-low (pressed = grounded), internal pull-up */
#define BTN_GPIO            GPIO_NUM_32
#define BTN_POLL_MS         10
#define CLICK_WINDOW_MS     350
#define LONG_PRESS_MS       2000

/* Pipeline handles moved to file scope so the control functions and the 
button task can reach them. */
static audio_pipeline_handle_t	pipeline;
static audio_element_handle_t 	fatfs_stream_reader;
static audio_element_handle_t 	mp3_decoder;
static audio_element_handle_t 	bt_stream_writer;

/* SD card playlist */
static playlist_operator_handle_t sdcard_list_handle = NULL;

/* Protects track switching (button task vs. auto-advance in the main loop) */
static SemaphoreHandle_t track_mutex = NULL;

typedef uint8_t esp_peer_bdname_t[ESP_BT_GAP_MAX_BDNAME_LEN + 1];

static const char			*TAG = "MP32_A2DP_SOURCE";
static esp_peer_bdname_t	remote_bt_device_name;
static bool 				device_found = false;
static esp_bd_addr_t 		remote_bd_addr = {0};

static audio_event_iface_handle_t	evt;
static esp_periph_set_handle_t		set;
static esp_periph_handle_t			bt_periph;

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

// Check if it's a .mp3 and adds it into a list of playable files
static void sdcard_url_save_cb(void *user_data, char *url)
{
	playlist_operator_handle_t handle = (playlist_operator_handle_t)user_data;
	esp_err_t ret = sdcard_list_save(handle, url);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "Failed to save URL to playlist: %s", url);
	}
}

/* Start (or restart) the current track from the beginning. 
Caller must hold track_mutex. */
static void player_start_current(void)
{
	char *url = NULL;
	if (sdcard_list_current(sdcard_list_handle, &url) == ESP_OK && url != NULL) {
		audio_element_set_uri(fatfs_stream_reader, url);
	}
	audio_pipeline_reset_ringbuffer(pipeline);
	audio_pipeline_reset_elements(pipeline);
	audio_pipeline_run(pipeline);
}

/* Switch to another track. step = +1 (next) or -1 (previous). */
static void player_switch_track(int step)
{
	char *url = NULL;
	esp_err_t ret = (step >= 0)
		? sdcard_list_next(sdcard_list_handle, 1, &url)
		: sdcard_list_prev(sdcard_list_handle, 1, &url);
	if (ret != ESP_OK || url == NULL) {
		ESP_LOGW(TAG, "No track to switch to");
		return;
	}

	xSemaphoreTake(track_mutex, portMAX_DELAY);
	ESP_LOGI(TAG, "Switching track: %s", url);
	audio_pipeline_stop(pipeline);
	audio_pipeline_wait_for_stop(pipeline);
	audio_pipeline_terminate(pipeline);
	audio_element_set_uri(fatfs_stream_reader, url);
	audio_pipeline_reset_ringbuffer(pipeline);
	audio_pipeline_reset_elements(pipeline);
	audio_pipeline_run(pipeline);
	xSemaphoreGive(track_mutex);
}

/* Toggle play/pause. Starts the current track if the pipeline is stopped. */
static void player_toggle_play_pause(void)
{
	audio_element_state_t st = audio_element_get_state(bt_stream_writer);

	xSemaphoreTake(track_mutex, portMAX_DELAY);
	switch (st) {
		case AEL_STATE_RUNNING:
			ESP_LOGI(TAG, "Pause");
			audio_pipeline_pause(pipeline);
			break;
		case AEL_STATE_PAUSED:
			ESP_LOGI(TAG, "Resume");
			audio_pipeline_resume(pipeline);
			break;
		default: /* INIT / FINISHED / stopped */
			ESP_LOGI(TAG, "Play");
			player_start_current();
			break;
	}
	xSemaphoreGive(track_mutex);
}

/* Stop playback. */
static void player_stop(void)
{
	xSemaphoreTake(track_mutex, portMAX_DELAY);
	ESP_LOGI(TAG, "Stop");
	audio_pipeline_stop(pipeline);
	audio_pipeline_wait_for_stop(pipeline);
	audio_pipeline_terminate(pipeline);
	xSemaphoreGive(track_mutex);
}

/* 
	Button task: polls GPIO32 and detects gestures.
	*   1 click  -> toggle play/pause
	*   2 clicks -> next track
	*   3 clicks -> previous track
	*   hold 2s  -> stop

*/
static void button_task(void *arg)
{
	gpio_set_direction(BTN_GPIO, GPIO_MODE_INPUT);
	gpio_set_pull_mode(BTN_GPIO, GPIO_PULLUP_ONLY);

	uint32_t click_count = 0;
	int64_t press_start_ms = 0;
	int64_t last_release_ms = 0;
	bool long_fired = false;
	int prev_level = 1;  /* released (pull-up) */

	while (1) {
		int level = gpio_get_level(BTN_GPIO);
		int64_t now_ms = esp_timer_get_time() / 1000;

		if (level == 0 && prev_level == 1) {
			/* Press edge: start measuring hold time. */
			press_start_ms = now_ms;
			long_fired = false;
		} else if (level == 0 && !long_fired
				&& (now_ms - press_start_ms) >= LONG_PRESS_MS) {
			/* Still held after LONG_PRESS_MS -> fire stop once. */
			long_fired = true;
			ESP_LOGI(TAG, "[button] long press -> stop");
			player_stop();
			click_count = 0;
		} else if (level == 1 && prev_level == 0) {
			/* Release edge: count this click (unless it was a long press). */
			if (!long_fired) {
				click_count++;
				last_release_ms = now_ms;
			}
		} else if (level == 1 && click_count > 0
				&& (now_ms - last_release_ms) >= CLICK_WINDOW_MS) {
			/* No more clicks within the window -> dispatch the gesture. */
			if (click_count == 1) {
				ESP_LOGI(TAG, "[button] single click -> play/pause");
				player_toggle_play_pause();
			} else if (click_count == 2) {
				ESP_LOGI(TAG, "[button] double click -> next");
				player_switch_track(+1);
			} else {
				ESP_LOGI(TAG, "[button] triple click -> previous");
				player_switch_track(-1);
			}
			click_count = 0;
		}

		prev_level = level;
		vTaskDelay(pdMS_TO_TICKS(BTN_POLL_MS));
	}
}

static void	cleanup(void)
{
	audio_pipeline_unregister(pipeline, bt_stream_writer);
	audio_pipeline_unregister(pipeline, fatfs_stream_reader);
	audio_pipeline_unregister(pipeline, mp3_decoder);
	audio_pipeline_deinit(pipeline);
	audio_element_deinit(bt_stream_writer);
	audio_element_deinit(fatfs_stream_reader);
	audio_element_deinit(mp3_decoder);
	esp_periph_set_destroy(set);
	esp_bluedroid_disable();
	esp_bluedroid_deinit();
	esp_bt_controller_disable();
	esp_bt_controller_deinit();
	esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
}

static void	stop(void)
{
	ESP_LOGI(TAG, "[ 7 ] Stop audio_pipeline");
	audio_pipeline_stop(pipeline);
	audio_pipeline_wait_for_stop(pipeline);
	audio_pipeline_terminate(pipeline);
	audio_pipeline_remove_listener(pipeline);
	sdcard_list_destroy(sdcard_list_handle);
	vSemaphoreDelete(track_mutex);
	esp_periph_set_stop_all(set);
	audio_event_iface_remove_listener(esp_periph_set_get_event_iface(set), evt);
	audio_event_iface_destroy(evt);
}

static void	event_loop(void)
{
	audio_event_iface_msg_t	msg;
	esp_err_t				ret;
	audio_element_info_t 	music_info = {0};

	while (1) 
	{
		ret = audio_event_iface_listen(evt, &msg, portMAX_DELAY);
		if (ret != ESP_OK) 
		{
			ESP_LOGE(TAG, "[ * ] Event interface error : %d", ret);
			continue ;
		}
		if (msg.source_type == AUDIO_ELEMENT_TYPE_ELEMENT
			&& msg.source == (void *) mp3_decoder
			&& msg.cmd == AEL_MSG_CMD_REPORT_MUSIC_INFO) 
		{
			audio_element_getinfo(mp3_decoder, &music_info);

			ESP_LOGI(TAG, "[ * ] Receive music info from mp3 decoder, sample_rates=%d, bits=%d, ch=%d",
					music_info.sample_rates, music_info.bits, music_info.channels);
			continue ;
		}
			
		/* Auto-advance when the current track finishes */
		if (msg.source_type == AUDIO_ELEMENT_TYPE_ELEMENT
			&& msg.cmd == AEL_MSG_CMD_REPORT_STATUS
			&& audio_element_get_state(fatfs_stream_reader) == AEL_STATE_FINISHED) 
		{
			ESP_LOGI(TAG, "[ * ] Track finished, advancing to the next");
			player_switch_track(+1);
			continue ;
		}
		if (msg.source_type == PERIPH_ID_BLUETOOTH && msg.source == (void *)bt_periph) 
		{
			if ((msg.cmd == PERIPH_BLUETOOTH_DISCONNECTED) || (msg.cmd == PERIPH_BLUETOOTH_AUDIO_SUSPENDED)) 
			{
				ESP_LOGW(TAG, "[ * ] Bluetooth disconnected or suspended");
				periph_bt_stop(bt_periph);
				break ;
			}
		}
	}
}

// It tells which file .mp3 to open and read from it:
static void	setup_uri(void)
{
	char	*current_url = NULL;

	ESP_LOGI(TAG, "[3.6] Set up uri (file as fatfs_stream, mp3 as mp3 decoder)");
	sdcard_list_current(sdcard_list_handle, &current_url);
	if (current_url != NULL)
		audio_element_set_uri(fatfs_stream_reader, current_url);
}

static void	register_and_link(void)
{
	const char	*link_tag[3] = {"file", "mp3", "bt"};

	ESP_LOGI(TAG, "[3.4] Register all elements to audio pipeline");
	audio_pipeline_register(pipeline, fatfs_stream_reader, "file");
	audio_pipeline_register(pipeline, mp3_decoder, "mp3");
	audio_pipeline_register(pipeline, bt_stream_writer, "bt");
	ESP_LOGI(TAG, "[3.5] Link it together [sdcard]-->fatfs_stream-->mp3_decoder-->bt_stream-->[bt sink]");
	audio_pipeline_link(pipeline, &link_tag[0], 3);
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

static void	bluetooth_config(esp_bt_controller_config_t	bt_cfg, esp_bt_pin_type_t pin_type, esp_bt_pin_code_t pin_code)
{
	ESP_ERROR_CHECK(esp_bt_controller_mem_release(ESP_BT_MODE_BLE));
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
	const char					*remote_name = CONFIG_BT_REMOTE_NAME;
	a2dp_stream_config_t		a2dp_config = 
	{
		.type = AUDIO_STREAM_WRITER,
		.user_callback = {0},
	};

	ESP_LOGI(TAG, "[3.0] Create audio pipeline for playback");
	pipeline = audio_pipeline_init(&pipeline_cfg);
	mem_assert(pipeline);
	ESP_LOGI(TAG, "[3.1] Create fatfs stream to read data from sdcard");
	fatfs_cfg.type = AUDIO_STREAM_READER;
	fatfs_stream_reader = fatfs_stream_init(&fatfs_cfg);
	ESP_LOGI(TAG, "[3.2] Create mp3 decoder to decode mp3 file");
	mp3_decoder = mp3_decoder_init(&mp3_cfg);
	ESP_LOGI(TAG, "[3.3] Create Bluetooth stream");
	pin_type = ESP_BT_PIN_TYPE_FIXED;
	bluetooth_config(bt_cfg, pin_type, pin_code);

	// Asyncronous function that loops the BT discovery
	esp_bt_gap_register_callback(bt_app_gap_cb);
	if (remote_name)
		memcpy(&remote_bt_device_name, remote_name, strlen(remote_name) + 1);
	else
		memcpy(&remote_bt_device_name, "ESP_SINK_STREAM_DEMO", ESP_BT_GAP_MAX_BDNAME_LEN);
	bt_stream_writer = a2dp_stream_init(&a2dp_config);
	bluetooth_launch();
}

static void	init_periph(void)
{
	esp_periph_config_t	periph_cfg = DEFAULT_ESP_PERIPH_SET_CONFIG();

	ESP_LOGI(TAG, "[ 2 ] Initialize peripherals (Bluetooth)");
	set = esp_periph_set_init(&periph_cfg);
}

static void	init_tracks(void)
{
	ESP_LOGI(TAG, "[1.1] Create mutex for track switching");
	track_mutex = xSemaphoreCreateMutex();
	ESP_LOGI(TAG, "[1.2] Create SD card playlist and scan for mp3 files");
	sdcard_list_create(&sdcard_list_handle);
	sdcard_scan(sdcard_url_save_cb, SD_MOUNT_POINT, 0, (const char *[]){"mp3"}, 1, sdcard_list_handle);
	sdcard_list_show(sdcard_list_handle);
}

static void	init(void)
{	
	audio_event_iface_cfg_t	evt_cfg = AUDIO_EVENT_IFACE_DEFAULT_CFG();

	init_tracks();
	init_periph();
	bluetooth_setup();
	register_and_link();
	setup_uri();
	ESP_LOGI(TAG, "[3.7] Create bt peripheral");
	bt_periph = bt_create_periph();
	ESP_LOGI(TAG, "[3.8] Start bt peripheral");
	esp_periph_start(set, bt_periph);
	ESP_LOGI(TAG, "[ 4 ] Set up event listener");
	evt = audio_event_iface_init(&evt_cfg);
	ESP_LOGI(TAG, "[4.1] Listening event from all elements of pipeline");
	audio_pipeline_set_listener(pipeline, evt);
	ESP_LOGI(TAG, "[4.2] Listening event from peripherals");
	audio_event_iface_set_listener(esp_periph_set_get_event_iface(set), evt);
	ESP_LOGI(TAG, "[ 5 ] Start audio_pipeline");

	// Lauch the pipeline but it will not work until connecting a Sink
	audio_pipeline_run(pipeline);
	ESP_LOGI(TAG, "[5.1] Start button task");
	xTaskCreate(button_task, "button_task", 3 * 1024, NULL, 5, NULL);
	ESP_LOGI(TAG, "[ 6 ] Listen for all pipeline events");

}

void bluetooth_init(void)
{
	esp_err_t   err = nvs_flash_init();

	esp_log_level_set("*", ESP_LOG_WARN);
    esp_log_level_set(TAG, ESP_LOG_INFO);
	if (err == ESP_ERR_NVS_NO_FREE_PAGES) 
	{
		ESP_ERROR_CHECK(nvs_flash_erase());
		err = nvs_flash_init();
	}
	init();
	event_loop();
	stop();
	cleanup();
}