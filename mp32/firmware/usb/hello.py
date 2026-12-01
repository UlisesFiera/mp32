import serial
import time

PORT = "/dev/cu.usbserial-A5069RR4"

with serial.Serial(PORT, 115200, timeout=2) as ser:
    time.sleep(2)

    data = bytes([0x00, 0x01, 0x02, 0xFF, 0xAB, 0xCD])
    ser.write(data)

    print("Binary data sent:", data.hex())