#!/bin/bash

set -e

ADF_PATH="/opt/esp/esp-adf/components/esp-adf-libs/esp_codec"

SONIC="$ADF_PATH/audio_sonic.c"
FORGE="$ADF_PATH/audio_forge.c"

echo "Applying ESP-ADF compatibility fixes..."

# Fix calloc argument order
sed -i 's/calloc(sizeof(short), BUF_SIZE)/calloc(BUF_SIZE, sizeof(short))/g' "$SONIC"

# Fix floating-point absolute value
sed -i 's/abs((sonic_speed - audio_forge->sonic_speed) \* 100)/fabsf((sonic_speed - audio_forge->sonic_speed) * 100)/g' "$FORGE"

sed -i 's/abs((sonic_pitch - audio_forge->sonic_pitch) \* 100)/fabsf((sonic_pitch - audio_forge->sonic_pitch) * 100)/g' "$FORGE"

# Suppress legacy RMT header warnings
PERIPH_CMAKE="/opt/esp/esp-adf/components/esp_peripherals/CMakeLists.txt"

if ! grep -q -- '-Wno-error=cpp' "$PERIPH_CMAKE"; then
    printf '\n# Prevent legacy RMT warning from stopping compilation\ntarget_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=cpp)\n' >> "$PERIPH_CMAKE"
fi

AUDIO_STREAM_CMAKE="/opt/esp/esp-adf/components/audio_stream/CMakeLists.txt"

if ! grep -q -- '-Wno-error=cpp' "$AUDIO_STREAM_CMAKE"; then
    printf '\n# Prevent legacy timer warning from stopping compilation\n' >> "$AUDIO_STREAM_CMAKE"
    printf '\n# Allow deprecated legacy driver warnings\n' >> "$AUDIO_STREAM_CMAKE"
    printf 'target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-error=cpp)\n' >> "$AUDIO_STREAM_CMAKE"
fi

echo "ESP-ADF compatibility fixes applied."
