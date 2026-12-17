**Bluetooth types:**    
    BLE GATT: Supports bidirectional data exchange with both iOS and macOS through native APIs. No MFi certification required.

    Bluetooth Classic SPP: Useful for serial data communication with compatible computers, but not generally accessible to third-party iOS applications.

    Bluetooth Classic A2DP: Audio streaming, not general-purpose data exchange.

**What is GAP?**
GAP stands for Generic Access Profile.

In Bluetooth Classic, GAP handles things such as:
- Device discovery.
- Device visibility.
- Connection-related events.
- Authentication and pairing.
- Encryption.

So GAP is the layer responsible for how Bluetooth devices find each other and establish relationships.

**What is A2DP?**
It's the BT profile we will use for audio transmission.

**What is AVRCP?**
It's the BT profile we will use for managing controllers (play, pause, etc.).

**What is NVS?**
NVS means Non-Volatile Storage.

It's a persistent key-value storage system used by ESP-IDF components, including Bluetooth functionality.

It allows information to survive power cycles.

***USB Serial Communication (UART)**
The protocol we use to send data over USB to the SD card.

Connect the ESP32 to your computer through USB.
Your computer sends data through the serial port.
The ESP32 receives the incoming bytes.
Your ESP32 writes those bytes to the SD card using the SD card driver.

**Info on our SD Module and SD inner functionings**
https://www.electronicwings.com/esp32/microsd-card-interfacing-with-esp32

**Our personalized Web to USB protocol**
We start by defining our commands:

| Command | Purpose |
|---|---|
| `connect` | Establish communication |
| `list` | Retrieve songs from SD card |
| `get` | Retrieve metadata |
| `put` | Writes a file into the SD card |
| `rm` | Removes a file from the SD card |
| `rm_all` | Erases all contents from the SD card |
| `get_status` | Get current device status |

Every message will be a single JSON object followed by a newline right after the bracket.
That newline indicates the end of the stream.

For `put`, after the JSON request the sender sends the decimal file size and a newline,
then sends up to 1024 file bytes at a time. The receiver replies `ACK` plus a newline
after each chunk is written to storage; the sender must wait for each ACK before sending
the next chunk. The final reply is the normal JSON response.

We have 3 types of messages:

*Request (frontend → ESP32)*
```json
{
  "type": "request",
  "id": 1,
  "command": "list"
}
```

*Response (ESP32 → frontend)*
```json
{
  "type": "response",
  "id": 1,
  "status": "ok",
  "data": ["song1.mp3", "song2.mp3"]
}
```

*Event (ESP32 → frontend)*
```json
{
  "type": "event",
  "event": "playback_started",
  "data": "song1.mp3"
}
```

**Notes**
For now, the board looks for a specific device over bluetooth. The name can be set in CONFIG_BT_REMOTE_NAME.