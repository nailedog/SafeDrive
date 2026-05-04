#!/bin/bash
PROJECT="/Users/gen/Desktop/Projects/safe-drive"
PORT="/dev/cu.usbmodemRFCX515HPQA2"
ESPTOOL="$HOME/.platformio/penv/bin/python3.11 $HOME/.platformio/packages/tool-esptoolpy/esptool.py"
FIRMWARE="$PROJECT/.pio/build/freenove-esp32-s3-wroom-n16r8/firmware.bin"
BOOTLOADER="$PROJECT/.pio/build/freenove-esp32-s3-wroom-n16r8/bootloader.bin"
PARTITIONS="$PROJECT/.pio/build/freenove-esp32-s3-wroom-n16r8/partitions.bin"

echo "=== SafeDrive Flash Tool ==="
echo "Hold BOOT + press RST now — will auto-catch the bootloader window..."
echo ""

attempt=0
while true; do
    attempt=$((attempt+1))
    printf "\rTry #%d — waiting for bootloader..." "$attempt"

    result=$($ESPTOOL \
        --chip esp32s3 \
        --port "$PORT" \
        --baud 460800 \
        --before no_reset \
        --no-stub \
        write_flash \
        --flash_mode dio \
        --flash_size 16MB \
        0x0000 "$BOOTLOADER" \
        0x8000 "$PARTITIONS" \
        0x10000 "$FIRMWARE" 2>&1)

    if echo "$result" | grep -q "Hash of data verified\|Leaving\|Hard resetting"; then
        echo ""
        echo "SUCCESS! Firmware uploaded."
        echo "$result" | grep -E "Writing|Hash|Leaving|reset"
        break
    fi

    if [ $attempt -ge 60 ]; then
        echo ""
        echo "Timed out after 60 attempts."
        echo "$result" | tail -3
        break
    fi
    sleep 0.3
done
