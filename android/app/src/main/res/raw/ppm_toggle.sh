#!/system/bin/sh
# ppm_toggle.sh — toggles or reads MediaTek PPM enabled state.
# arg $1: "on" | "off" | "status"
# converts kernel's wordy text into clean 1/0 output.

if [ "$1" = "on" ]; then
    echo 1 > /proc/ppm/enabled
elif [ "$1" = "off" ]; then
    echo 0 > /proc/ppm/enabled
fi

raw=$(cat /proc/ppm/enabled 2>/dev/null)

case "$raw" in
    *enabled*) echo 1 ;;
    *disabled*) echo 0 ;;
    *) echo "$raw" ;;
esac