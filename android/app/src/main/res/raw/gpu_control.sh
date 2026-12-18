#!/system/bin/sh
# gpu_control.sh — controls Mali GPU DVFS on/off, force-max freq, and unlock.
# on/off/status = DVFS toggle. max = lock to 1000MHz. unlock = release lock.

DVFS_NODE="/sys/module/ged/parameters/gpu_dvfs_enable"
FREQ_NODE="/proc/gpufreq/gpufreq_opp_freq"

case "$1" in
  on)
    echo 1 > $DVFS_NODE
    cat $DVFS_NODE
    ;;
  off)
    echo 0 > $DVFS_NODE
    cat $DVFS_NODE
    ;;
  status)
    cat $DVFS_NODE
    ;;
  max)
    echo 1000000 > $FREQ_NODE
    echo "locked to 1000MHz"
    ;;
  unlock)
    echo 0 > $FREQ_NODE
    echo "unlocked"
    ;;
  *)
    echo "usage: gpu_control.sh {on|off|status|max|unlock}"
    ;;
esac