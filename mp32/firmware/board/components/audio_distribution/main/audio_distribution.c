#include "audio_distribution.h"

#define SD_MOUNT_POINT		"/sdcard"
#define BTN_GPIO			GPIO_NUM_32
#define BTN_POLL_MS			10
#define CLICK_WINDOW_MS		350
#define LONG_PRESS_MS		2000

static const char					*TAG = "MP32_AUDIO";
static audio_pipeline_handle_t		pipeline;
static audio_element_handle_t		fatfs_stream_reader;
static audio_element_handle_t		mp3_decoder;
static audio_element_handle_t		bt_stream_writer;
static playlist_operator_handle_t	sdcard_list_handle;
static audio_event_iface_handle_t	event_iface;
static SemaphoreHandle_t			track_mutex;
static TaskHandle_t					button_task_handle;
static TaskHandle_t					event_task_handle;
static volatile bool				audio_running;

static void	player_start_current(void)
{
    char	*url = NULL;
    esp_err_t	err;

    err = sdcard_list_current(sdcard_list_handle, &url);
    if (err != ESP_OK || url == NULL)
    {
        ESP_LOGW(TAG, "No current track is available");
        return ;
    }
    err = audio_element_set_uri(fatfs_stream_reader, url);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "Could not set track URI: %s", esp_err_to_name(err));
        return ;
    }
    audio_pipeline_reset_ringbuffer(pipeline);
    audio_pipeline_reset_elements(pipeline);
    err = audio_pipeline_run(pipeline);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Could not start playback: %s", esp_err_to_name(err));
}

static void	player_switch_track(int step)
{
    char		*url = NULL;
    esp_err_t	err;

    xSemaphoreTake(track_mutex, portMAX_DELAY);
    if (step >= 0)
        err = sdcard_list_next(sdcard_list_handle, 1, &url);
    else
        err = sdcard_list_prev(sdcard_list_handle, 1, &url);
    if (err != ESP_OK || url == NULL)
    {
        ESP_LOGW(TAG, "No track available to switch to");
        xSemaphoreGive(track_mutex);
        return ;
    }
    ESP_LOGI(TAG, "Switching track to %s", url);
    audio_pipeline_stop(pipeline);
    audio_pipeline_wait_for_stop(pipeline);
    audio_pipeline_terminate(pipeline);
    audio_element_set_uri(fatfs_stream_reader, url);
    audio_pipeline_reset_ringbuffer(pipeline);
    audio_pipeline_reset_elements(pipeline);
    err = audio_pipeline_run(pipeline);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Could not start track: %s", esp_err_to_name(err));
    xSemaphoreGive(track_mutex);
}

static void	player_toggle_play_pause(void)
{
    esp_err_t err;

    xSemaphoreTake(track_mutex, portMAX_DELAY);
    switch (audio_element_get_state(bt_stream_writer))
    {
    case AEL_STATE_RUNNING:
        err = audio_pipeline_pause(pipeline);
        break ;
    case AEL_STATE_PAUSED:
        err = audio_pipeline_resume(pipeline);
        break ;
    default:
        player_start_current();
        err = ESP_OK;
        break ;
    }
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Could not change playback state: %s", esp_err_to_name(err));
    xSemaphoreGive(track_mutex);
}

static void	player_stop(void)
{
    esp_err_t err;

    xSemaphoreTake(track_mutex, portMAX_DELAY);
    err = audio_pipeline_stop(pipeline);
    if (err == ESP_OK)
        err = audio_pipeline_wait_for_stop(pipeline);
    if (err == ESP_OK)
        err = audio_pipeline_terminate(pipeline);
    if (err != ESP_OK)
        ESP_LOGE(TAG, "Could not stop playback: %s", esp_err_to_name(err));
    xSemaphoreGive(track_mutex);
}

static void	dispatch_button_gesture(uint32_t click_count)
{
    if (click_count == 1)
        player_toggle_play_pause();
    else if (click_count == 2)
        player_switch_track(+1);
    else
        player_switch_track(-1);
}

static void	button_task(void *arg)
{
    uint32_t	click_count = 0;
    int64_t		press_start_ms = 0;
    int64_t		last_release_ms = 0;
    bool		long_press_fired = false;
    int			previous_level = 1;
    int			level;
    int64_t		now_ms;

    gpio_set_direction(BTN_GPIO, GPIO_MODE_INPUT);
    gpio_set_pull_mode(BTN_GPIO, GPIO_PULLUP_ONLY);
    while (audio_running)
    {
        level = gpio_get_level(BTN_GPIO);
        now_ms = esp_timer_get_time() / 1000;

        if (level == 0 && previous_level == 1)
        {
            press_start_ms = now_ms;
            long_press_fired = false;
        }
        else if (level == 0 && !long_press_fired &&
            now_ms - press_start_ms >= LONG_PRESS_MS)
        {
            long_press_fired = true;
            click_count = 0;
            player_stop();
        }
        else if (level == 1 && previous_level == 0 && !long_press_fired)
        {
            click_count++;
            last_release_ms = now_ms;
        }
        else if (level == 1 && click_count > 0 &&
            now_ms - last_release_ms >= CLICK_WINDOW_MS)
        {
            dispatch_button_gesture(click_count);
            click_count = 0;
        }
        previous_level = level;
        vTaskDelay(pdMS_TO_TICKS(BTN_POLL_MS));
    }
    button_task_handle = NULL;
    vTaskDelete(NULL);
}

static void	log_music_info(void)
{
    audio_element_info_t music_info = {0};

    audio_element_getinfo(mp3_decoder, &music_info);
    ESP_LOGI(TAG, "Audio: %d Hz, %d-bit, %d channel(s)",
        music_info.sample_rates, music_info.bits, music_info.channels);
}

static void	handle_audio_event(audio_event_iface_msg_t *message)
{
    if (message->source_type == AUDIO_ELEMENT_TYPE_ELEMENT &&
        message->source == (void *)mp3_decoder &&
        message->cmd == AEL_MSG_CMD_REPORT_MUSIC_INFO)
        log_music_info();
    else if (message->source_type == AUDIO_ELEMENT_TYPE_ELEMENT &&
        message->cmd == AEL_MSG_CMD_REPORT_STATUS &&
        audio_element_get_state(fatfs_stream_reader) == AEL_STATE_FINISHED)
        player_switch_track(+1);
}

static void	event_task(void *arg)
{
    audio_event_iface_msg_t	message;
    esp_err_t				err;

    while (audio_running)
    {
        err = audio_event_iface_listen(event_iface, &message, pdMS_TO_TICKS(100));
        if (err == ESP_ERR_TIMEOUT || err == ESP_FAIL)
            continue ;
        if (err != ESP_OK)
        {
            if (audio_running)
                ESP_LOGE(TAG, "Audio event error: %s", esp_err_to_name(err));
            continue 
        }
        handle_audio_event(&message);
    }
    event_task_handle = NULL;
    vTaskDelete(NULL);
}

static void	save_playlist_url(void *user_data, char *url)
{
    playlist_operator_handle_t	list = user_data;
    esp_err_t 					err = sdcard_list_save(list, url);

    if (err != ESP_OK)
        ESP_LOGE(TAG, "Could not add %s to playlist: %s", url, esp_err_to_name(err));
}

static void	scan_sd_card(void)
{
    sdcard_list_create(&sdcard_list_handle);
    if (sdcard_list_handle == NULL)
        return ;
    sdcard_scan(save_playlist_url, SD_MOUNT_POINT, 0,
        (const char *[]){"mp3"}, 1, sdcard_list_handle);
    sdcard_list_show(sdcard_list_handle);
}

static esp_err_t	create_audio_elements(void)
{
    audio_pipeline_cfg_t		pipeline_config = DEFAULT_AUDIO_PIPELINE_CONFIG();
    fatfs_stream_cfg_t			fatfs_config = FATFS_STREAM_CFG_DEFAULT();
    mp3_decoder_cfg_t			decoder_config = DEFAULT_MP3_DECODER_CONFIG();
    a2dp_stream_config_t		bluetooth_config = {
        .type = AUDIO_STREAM_WRITER,
        .user_callback = {0},
    };

    pipeline = audio_pipeline_init(&pipeline_config);
    fatfs_config.type = AUDIO_STREAM_READER;
    fatfs_stream_reader = fatfs_stream_init(&fatfs_config);
    mp3_decoder = mp3_decoder_init(&decoder_config);
    bt_stream_writer = a2dp_stream_init(&bluetooth_config);
    if (pipeline == NULL || fatfs_stream_reader == NULL ||
        mp3_decoder == NULL || bt_stream_writer == NULL)
        return (ESP_ERR_NO_MEM);
    return (ESP_OK);
}

static esp_err_t	register_audio_elements(void)
{
    const char	*link_tags[] = {"file", "mp3", "bt"};
    esp_err_t	err;

    err = audio_pipeline_register(pipeline, fatfs_stream_reader, "file");
    if (err != ESP_OK)
        return (err);
    err = audio_pipeline_register(pipeline, mp3_decoder, "mp3");
    if (err != ESP_OK)
        return (err);
    err = audio_pipeline_register(pipeline, bt_stream_writer, "bt");
    if (err != ESP_OK)
        return (err);
    return (audio_pipeline_link(pipeline, link_tags, 3));
}

static esp_err_t	set_initial_track(void)
{
    char		*url = NULL;
    esp_err_t	err;

    err = sdcard_list_current(sdcard_list_handle, &url);
    if (err != ESP_OK)
        return (err);
    if (url == NULL)
        return (ESP_ERR_NOT_FOUND);
    return (audio_element_set_uri(fatfs_stream_reader, url));
}

static esp_err_t	create_audio_event_iface(void)
{
    audio_event_iface_cfg_t event_config = AUDIO_EVENT_IFACE_DEFAULT_CFG();

    event_iface = audio_event_iface_init(&event_config);
    if (event_iface == NULL)
        return (ESP_ERR_NO_MEM);
    return (audio_pipeline_set_listener(pipeline, event_iface));
}

static void	wait_for_audio_tasks(void)
{
    while (button_task_handle != NULL || event_task_handle != NULL)
        vTaskDelay(pdMS_TO_TICKS(10));
}

static void	destroy_audio_elements(void)
{
    if (pipeline != NULL)
    {
        audio_pipeline_stop(pipeline);
        audio_pipeline_wait_for_stop(pipeline);
        audio_pipeline_terminate(pipeline);
        if (event_iface != NULL)
            audio_pipeline_remove_listener(pipeline);
        if (bt_stream_writer != NULL)
            audio_pipeline_unregister(pipeline, bt_stream_writer);
        if (fatfs_stream_reader != NULL)
            audio_pipeline_unregister(pipeline, fatfs_stream_reader);
        if (mp3_decoder != NULL)
            audio_pipeline_unregister(pipeline, mp3_decoder);
        audio_pipeline_deinit(pipeline);
        pipeline = NULL;
    }
    if (event_iface != NULL)
    {
        audio_event_iface_destroy(event_iface);
        event_iface = NULL;
    }
    if (bt_stream_writer != NULL)
    {
        audio_element_deinit(bt_stream_writer);
        bt_stream_writer = NULL;
    }
    if (fatfs_stream_reader != NULL)
    {
        audio_element_deinit(fatfs_stream_reader);
        fatfs_stream_reader = NULL;
    }
    if (mp3_decoder != NULL)
    {
        audio_element_deinit(mp3_decoder);
        mp3_decoder = NULL;
    }
    if (sdcard_list_handle != NULL)
    {
        sdcard_list_destroy(sdcard_list_handle);
        sdcard_list_handle = NULL;
    }
    if (track_mutex != NULL)
    {
        vSemaphoreDelete(track_mutex);
        track_mutex = NULL;
    }
}

static esp_err_t	start_audio_tasks(void)
{
    if (xTaskCreate(button_task, "audio_button", 3 * 1024, NULL, 5,
        &button_task_handle) != pdPASS)
        return (ESP_ERR_NO_MEM);
    if (xTaskCreate(event_task, "audio_events", 3 * 1024, NULL, 5,
        &event_task_handle) != pdPASS)
    {
        audio_running = false;
        wait_for_audio_tasks();
        return (ESP_ERR_NO_MEM);
    }
    return (ESP_OK);
}

esp_err_t	audio_distribution_start(void)
{
    esp_err_t err;

    if (audio_running || pipeline != NULL)
        return (ESP_ERR_INVALID_STATE);
    track_mutex = xSemaphoreCreateMutex();
    if (track_mutex == NULL)
        return (ESP_ERR_NO_MEM);
    scan_sd_card();
    if (sdcard_list_handle == NULL)
    {
        destroy_audio_elements();
        return (ESP_ERR_NOT_FOUND);
    }
    err = create_audio_elements();
    if (err != ESP_OK)
        goto fail;
    err = register_audio_elements();
    if (err != ESP_OK)
        goto fail;
    err = set_initial_track();
    if (err != ESP_OK)
        goto fail;
    err = create_audio_event_iface();
    if (err != ESP_OK)
        goto fail;
    err = audio_pipeline_run(pipeline);
    if (err != ESP_OK)
        goto fail;
    audio_running = true;
    err = start_audio_tasks();
    if (err != ESP_OK)
        goto fail;
    err = bluetooth_start_audio_sink_discovery(CONFIG_BT_REMOTE_NAME);
    if (err != ESP_OK)
        goto fail;
    ESP_LOGI(TAG, "Audio streaming mode started");
    return (ESP_OK);

fail:
    audio_distribution_stop();
    return (err);
}

void	audio_distribution_stop(void)
{
    audio_running = false;
    wait_for_audio_tasks();
    bluetooth_disconnect_audio_sink();
    destroy_audio_elements();
    ESP_LOGI(TAG, "Audio streaming mode stopped");
}
