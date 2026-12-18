#!/system/bin/sh
# governor_tool.sh — sets cpufreq governor across all 8 cores, or reads cpu0's value.
# arg $1: governor name (e.g. performance/schedutil/powersave/ondemand) OR "status"

if [ "$1" != "status" ]; then
    for i in 0 1 2 3 4 5 6 7; do
        chmod 644 /sys/devices/system/cpu/cpu$i/cpufreq/scaling_governor
        echo "$1" > /sys/devices/system/cpu/cpu$i/cpufreq/scaling_governor
    done
fi

cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor