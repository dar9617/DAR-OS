#!/system/bin/sh
# Starts face unlock after the phone is up. A start that ends in a restart of the phone, or in a service that keeps
# crashing, is counted; after two of those face unlock stays off until the next version of the ROM.
P=persist.sys.daros.face
S=sec-biometrics-face-aidl
B=$(getprop ro.unica.timestamp)
set -- $(getprop $P)
[ "$1" = "$B" ] || set -- "$B" 0
[ "$2" -ge 2 ] && exit 0
setprop $P "$B $(($2 + 1))"
sync
start $S
sleep 5
PID=$(getprop init.svc_debug_pid.$S)
sleep 85
if [ "$PID" ] && [ "$PID" = "$(getprop init.svc_debug_pid.$S)" ]; then
    setprop $P "$B 0"
else
    stop $S
fi
