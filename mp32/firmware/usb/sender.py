
import serial
import time
import os
import json
import re

from serial.tools import list_ports

ESPPORT = next(
    (p.device for p in list_ports.comports()
        if p.vid == 0x0403 and p.pid == 0x6001),
    None
)
if ESPPORT is None:
    raise RuntimeError("ESP32 not detected")

PORT = ESPPORT
CHUNK_SIZE = 1024
ANSI_ESCAPE = re.compile(rb"\x1b\[[0-?]*[ -/]*[@-~]")
BAUDRATE = 115200

def read_json_response(esp):
    while True:
        line = esp.readline().decode("utf-8", errors="replace").strip()
        if not line:
            print("No response received (timeout)")
            return
        try:
            response = json.loads(line)
        except json.JSONDecodeError:
            print(f"Device log: {line}")
            continue
        print(f"Received: {line}")
        print("Parsed response:")
        print(json.dumps(response, indent=4))
        return

def talk(cmd: str, esp: serial.Serial):
    data = ""
    file_path = ""
    file_size = 0
    if cmd == "put":
        file_path = os.path.abspath(input("Provide file path: ").strip())
        if not os.path.isfile(file_path):
            print("File does not exist")
            return
        if os.path.splitext(file_path)[1] != ".mp3":
            print("Only .mp3 files can be sent")
            return
        file_size = os.path.getsize(file_path)
        if file_size == 0:
            print("Cannot send an empty file")
            return
        data = file_path
    print(f"Connected to ESP32 on {PORT}")
    request = {
        "type": "request",
        "id": 1,
        "command": cmd,
        "data": data
    }
    message = json.dumps(request) + "\n"
    esp.write(message.encode("utf-8"))
    print(f"Sent: {message.strip()}")
    if cmd == "put":
        esp.write(f"{file_size}\n".encode("ascii"))
        with open(file_path, "rb") as file:
            while chunk := file.read(CHUNK_SIZE):
                esp.write(chunk)
                ack = esp.readline()
                if ack != b"ACK\n":
                    detail = ack.decode("utf-8", errors="replace").strip()
                    print(f"File transfer failed: {detail or 'no chunk acknowledgment'}")
                    return
        print("File transmission completed")
    read_json_response(esp)

if __name__ == "__main__":
    try:
        with serial.Serial(PORT, BAUDRATE, timeout=30) as esp:
            time.sleep(2)
            while True:
                cmd = input("Command [connect, list, put, disconnect]: ")
                talk(cmd, esp)
                if cmd == "disconnect":
                    break
    except serial.SerialException as e:
        print(f"Serial error: {e}")