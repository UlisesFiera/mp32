
import serial
import time
import os
import re

PORT = "/dev/cu.usbserial-A5069RR4"
CHUNK_SIZE = 1024
ANSI_ESCAPE = re.compile(rb"\x1b\[[0-?]*[ -/]*[@-~]")

def read_response(ser):
    while True:
        line = ser.readline()
        if not line:
            raise TimeoutError("Timed out waiting for ESP32 response")
        response = ANSI_ESCAPE.sub(b"", line).decode("utf-8", errors="replace").strip()
        return response

def send():
    with serial.Serial(PORT, 115200, timeout=2) as ser:
        cmd = input("Action: ")
        ser.write((cmd + "\n").encode("utf-8"))
        response = read_response(ser)
        print(f"Response detected: {response}")
        if response == "REJECT":
            print("ESP32 rejected the file. Skipping.")
            return 
        if response == "DONE":
            print("Task completed.")
            return
        if response == "LOG":
            response = read_response(ser)
            print(response)
        if response == "WRITE":
            path = input("File path: ")
            if not os.path.isfile(path):
                print("File does not exist")
                exit()
            file_size = os.path.getsize(path)
            ser.write((path + "\n").encode("utf-8"))
            response = read_response(ser)
            if response == "REJECT":
                print("ESP32 rejected the file. Skipping.")
                return 
            if response == "READY":
                time.sleep(0.1)
                ser.write((str(file_size) + "\n").encode("utf-8"))
                time.sleep(0.1)
                with open(path, "rb") as file:
                    while chunk := file.read(CHUNK_SIZE):
                        ser.write(chunk)
                print("Path sent:", path)
                print("File size:", file_size)
                print("File transmission completed")

def connect():
    with serial.Serial(PORT, 115200, timeout=2) as ser:
        ser.write(("CONNECT\n").encode("utf-8"))
        response = read_response(ser)
        print(f"Response detected: {response}")
        if response == "ACCEPT\n":
            send()

if __name__ == "__main__":
    connect()
