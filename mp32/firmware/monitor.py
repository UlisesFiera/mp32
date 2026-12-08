import subprocess
import os

PORT = os.environ.get("ESPPORT")
serial = "SD mounting and USB testing ready."

process = subprocess.Popen(
    ["idf.py", "-p", PORT, "monitor"],
    stdout=subprocess.PIPE,
    stderr=subprocess.STDOUT,
    text=True,
    bufsize=1
)

try:
    for line in process.stdout:
        print(line, end="")
        if serial in line:
            print("Target message detected. Stopping monitor.")
            process.terminate()
            break
except KeyboardInterrupt:
    process.terminate()
finally:
    process.wait()