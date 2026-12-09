#!/usr/bin/env bash
set -euo pipefail

BT_DIR=/project/board/audio_distribution
MAIN=/project/board

echo "########## FLASHING INIT ##########"

echo "Applying patch to bluetooth handler..."
bash board/scripts/fix_esp_adf.sh

echo "Building..."
cd "$MAIN"
idf.py build

echo "Flashing firmware..."
cd "$MAIN/build"
python -m esptool --chip esp32 -p "$ESPPORT" -b 460800 \
    --before default_reset --after hard_reset write_flash @flash_args

echo "Starting firmware monitor..."
cd "$MAIN"
python3 /project/monitor.py

echo "########## FLASHING COMPLETE ##########"
