#!/system/bin/sh
# Starts face unlock after the phone is up. A start that ends in a restart of the phone, or in a service that keeps
# crashing, is counted; after three of those face unlock stays off until the next version of the ROM.
# This label may not start services: init does it when debug.daros.face changes (see customize.sh).
B=$(getprop ro.unica.timestamp)
set -- $(settings get global daros_face)
[ "$1" = "$B" ] || set -- "$B" 0
[ "$2" -ge 3 ] && exit 0
settings put global daros_face "$B $(($2 + 1))"
sleep 3
sync
F() { pidof vendor.samsung.hardware.biometrics.face-service; }
setprop debug.daros.face 1
sleep 5
P=$(F)
sleep 85
if [ "$P" ] && [ "$P" = "$(F)" ]; then
    settings put global daros_face "$B 0"
else
    setprop debug.daros.face 0
fi
