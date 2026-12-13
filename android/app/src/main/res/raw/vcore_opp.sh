#!/system/bin/sh
# vcore_opp.sh — forces MTK DVFSRC VCORE/DRAM OPP level via root shell.
# max     -> forces OPP0  (0.8V / 3600MHz, ultimate max performance)
# battery -> forces OPP15 (0.65V / 1534MHz, ultimate max battery saving)
# status  -> reads back current live dvfsrc_dump for confirmation

NODE=/sys/devices/platform/10012000.dvfsrc/helio-dvfsrc/dvfsrc_force_vcore_dvfs_opp
DUMP=/sys/devices/platform/10012000.dvfsrc/helio-dvfsrc/dvfsrc_dump

case "$1" in
  max)
    chmod 644 $NODE
    echo '0' > $NODE
    cat $DUMP
    ;;
  battery)
    chmod 644 $NODE
    echo '15' > $NODE
    cat $DUMP
    ;;
  status)
    cat $DUMP
    ;;
  *)
    echo "usage: vcore_opp.sh [max|battery|status]"
    ;;
esac