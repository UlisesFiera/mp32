# MP32 — A2DP Source Firmware (`a2dp_source`)

This is the ESP32 firmware that turns the device into a **Bluetooth Classic A2DP
Source**. It reads `.mp3` files from the micro-SD card, decodes them in software,
and streams the resulting audio over Bluetooth as an A2DP source (SBC-encoded).

It is the **ESP32 half** of the MP32 architecture:

```
[ESP32: this firmware]  --A2DP (Bluetooth Classic)-->  [Linux sink (BlueALSA)]
                                                          --> WebSocket/Opus --> [browser]
```

---

## 1. Purpose and context (why this exists)

The MP32 device does **not** play audio locally (no DAC, no I2S, no amplifier).
Its only job on the audio path is to *transmit*: read bits from the SD card,
decode them, and re-emit them digitally over the radio.

Two facts drive the whole design:

- **A browser cannot receive A2DP.** The Web Bluetooth API only exposes BLE/GATT.
  Therefore a Linux intermediary must receive the A2DP stream, re-encode it to
  Opus and forward it to the browser over WebSocket. This firmware is the
  *emitter* side of that chain.
- **The board is a bare ESP32-WROOM-32** — no PSRAM and no audio codec chip.
  Every choice below (which framework, how memory is configured, how the SD is
  mounted) is a consequence of that constraint.

---

## 2. Hardware profile

| Item        | Detail                                              |
| ----------- | --------------------------------------------------- |
| SoC         | ESP32 (classic, dual-core Xtensa)                   |
| PSRAM       | ❌ None                                             |
| Audio codec | ❌ None (no local audio output)                      |
| SD card     | SPI: **CS=5, MOSI=23, MISO=19, SCLK=18** (`SPI3`/VSPI), FAT32 |
| Button      | **GPIO32**, active-low (pressed = grounded), internal pull-up |
| Flash       | 4 MB (custom partition table, 3 MB app)             |

---

## 3. Architecture and data flow

The audio pipeline is an ESP-ADF pipeline of three elements:

```
[SD card] --> fatfs_stream (reader) --> mp3_decoder --> a2dp_stream (writer) --> [BT sink]
              "file"                    "mp3"           "bt"
```

- **`fatfs_stream`** reads raw MP3 bytes from the file.
- **`mp3_decoder`** decodes MP3 → PCM (Helix decoder, CPU only).
- **`a2dp_stream`** hands the PCM to Bluedroid, which encodes it to SBC and
  transmits it as an A2DP source.

The track list is held in RAM by ESP-ADF's **`playlist`** component: at boot we
scan `/sdcard` for `.mp3` files (`sdcard_scan`) and store their URLs in a list
(`sdcard_list`). "Next track" = move the list cursor and re-point the reader.

Control comes from a **single physical button** with gestures (see §4).

---

## 4. Runtime behavior (end to end)

On boot, `app_main()` runs this sequence:

1. Init NVS (stores Bluetooth pairing keys).
2. Mount the SD card at `/sdcard`.
3. Create the in-RAM playlist and scan `/sdcard` for `.mp3` files.
4. Create the three pipeline elements and link them `file → mp3 → bt`.
5. Turn on Bluetooth Classic (Bluedroid, **BR/EDR-only**), release the BLE
   memory, and start device discovery.
6. Register the GAP callback — from here on, discovery happens **asynchronously**.
7. Set the first playlist URL as the current track.
8. Run the pipeline and start the button task.
9. Block in an **event loop**, reacting to:

| Event | Action |
| ----- | ------ |
| `AEL_MSG_CMD_REPORT_MUSIC_INFO` | log sample rate / bits / channels |
| `AEL_MSG_CMD_REPORT_STATUS` + `FINISHED` | auto-advance to the next track |
| `PERIPH_BLUETOOTH_DISCONNECTED` / `..._AUDIO_SUSPENDED` | stop and tear down |

The **Bluetooth connection itself is not made inside `app_main()`**. It is made
inside `bt_app_gap_cb`: when discovery finds a device whose name matches
`CONFIG_BT_REMOTE_NAME`, the callback stores its MAC and calls
`esp_a2d_source_connect()`.

### Button gestures (GPIO32)

| Gesture            | Action                            |
| ------------------ | --------------------------------- |
| 1 click            | toggle play / pause               |
| 2 clicks           | next track                        |
| 3+ clicks          | previous track                    |
| hold 2 s           | stop                              |

The gesture detector counts clicks within a 350 ms window and measures hold
time against a 2 s threshold. See `button_task()` in §5.4.

---

## 5. Function reference

### 5.1 Bluetooth discovery & pairing helpers

| Function | Role |
| -------- | ---- |
| `bda2str()` | Format a Bluetooth MAC address as `xx:xx:...` (logging only). |
| `get_name_from_eir()` | Extract the device name from the Extended Inquiry Response (EIR) of a discovered device. |
| `filter_inquiry_scan_result()` | For each discovered device, read its name; if it matches the target sink name, save its MAC and stop discovery. |
| `bt_app_gap_cb()` | **Async** GAP callback. Handles discovery results, discovery state changes and PIN requests. When the target is found it triggers `esp_a2d_source_connect()`. This is where the connection actually happens. |

### 5.2 Storage

| Function | Role |
| -------- | ---- |
| `mount_sdcard()` | Initialize the SPI bus on SPI3/VSPI with the project pins, then mount FAT at `/sdcard` (`esp_vfs_fat_sdspi_mount`). |
| `sdcard_url_save_cb()` | Callback invoked by `sdcard_scan()` once per `.mp3` found; saves its URL into the playlist. |

Note: `sdcard_scan` produces URLs of the form `file://sdcard/0001.mp3`
(the `file://` prefix is an ESP-ADF convention, not an HTTP URL).

### 5.3 Playback control

These are the only functions allowed to mutate playback state. All of them are
mutually exclusive thanks to `track_mutex`.

| Function | Role |
| -------- | ---- |
| `player_start_current()` | (Re)start the current track from the beginning. Caller must hold `track_mutex`. |
| `player_switch_track(step)` | Move the playlist cursor (`+1` next, `-1` previous), stop the pipeline, point the reader at the new URL and restart. |
| `player_toggle_play_pause()` | State machine: `RUNNING` → pause, `PAUSED` → resume, otherwise → start current. |
| `player_stop()` | Stop and terminate the pipeline. The next "play" restarts the current track. |

### 5.4 Input (gestures)

| Function | Role |
| -------- | ---- |
| `button_task()` | FreeRTOS task (10 ms poll) that debounces the button and detects single/double/triple click and long press, then calls the matching `player_*` function. |

### 5.5 Entry point

| Function | Role |
| -------- | ---- |
| `app_main()` | Boot orchestration: SD + playlist, pipeline build, Bluetooth init + discovery, event loop (auto-advance, BT teardown), and final cleanup. |

---

## 6. Design decisions (and why)

- **ESP-ADF on `release/v2.x` + ESP-IDF v5.3.** The ESP-ADF `master` branch is
  the future v3.0 and is **incompatible** with v2.x; the supported IDF range for
  `release/v2.x` is v5.1–v5.5. This is a stable, officially-supported combo.
- **No codec board, no `audio_board_init()`.** The board has no codec chip and
  produces no local audio, so the board/codec initialization from the reference
  example was removed.
- **Direct SD mount (`esp_vfs_fat_sdspi_mount`) instead of `audio_board_sdcard_init()`**.
  It decouples us from Espressif's audio-board matrix and uses exactly the
  project's SPI pins.
- **No PSRAM.** The reference example's `sdkconfig` enabled PSRAM
  (`CONFIG_SPIRAM`, `CONFIG_BT_ALLOCATION_FROM_SPIRAM_FIRST`, …), which would
  crash this board. Those options are removed, and the firmware runs
  **BR/EDR-only**, releasing the BLE controller memory so the A2DP stack fits in
  internal RAM.
- **`playlist` component for the track list + auto-advance.** Reuses Espressif's
  own `sdcard_scan`/`sdcard_list` instead of hand-rolling directory iteration.
- **Custom button gesture detector.** ESP-ADF's `input_key_service` only
  detects single click and long press in `release/v2.x`, so the single/double/
  triple-click logic is implemented directly over GPIO polling.
- **A `track_mutex`.** The button task and the event-loop auto-advance run in
  different FreeRTOS tasks and must not interleave playlist/pipeline operations.
- **No Wi-Fi.** A2DP and Wi-Fi share the single radio and do not coexist well;
  Wi-Fi is intentionally off. Remote control is planned over **AVRCP** (the
  standard A2DP control profile) later; the physical button is the control
  surface for now.

---

## 7. Configuration

| Option (Kconfig)   | Meaning                                        | Default |
| ------------------ | ---------------------------------------------- | ------- |
| `BT_REMOTE_NAME`   | BT device name of the sink to discover/connect | `ESP_SINK_STREAM_DEMO` |
| `MP3_FILE_URI`     | *(deprecated, no longer used — the playlist drives track selection)* | `/sdcard/test.mp3` |

Change them with `idf.py menuconfig` or via `sdkconfig.defaults`.

---

## 8. Build and flash

From the repository root:

```bash
# Build the Docker image (pulls espressif/idf:v5.3 + clones ESP-ADF)
make build-fw-image

# Build + flash + open the serial monitor (board must be connected via USB)
make fw
```

Compile-only check (no board needed):

```bash
docker run --rm -v "$PWD/mp32/firmware:/project" mp32-esp-idf \
    bash -c "cd /project/a2dp_source && idf.py build"
```

---

## 9. Known caveats and next steps

- **Which element reports `FINISHED` is to be confirmed at runtime.** The
  auto-advance listens on the `fatfs_stream_reader` state; if it does not fire,
  check the log for which element emits `AEL_MSG_CMD_REPORT_STATUS` and adjust
  (one-line change).
- **Playlist order is FAT32 directory order (insertion order), not
  alphabetical.** If deterministic `0001 → 0002 → 0003` order is required,
  either write files in order or add explicit sorting.
- **`sdcard_scan` depth is 0** — only files in the SD root are picked up. Raise
  `depth` if songs live in subfolders.
- **Pairing uses a fixed legacy PIN `1234`.** For the final Linux sink we may
  switch to Secure Simple Pairing.
- **Memory is tight** (no PSRAM). Monitor `esp_get_free_heap_size()` if we add
  features.
- **Requires 4 MB flash** (3 MB app partition); it will not fit on a 2 MB chip.