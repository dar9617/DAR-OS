#!/system/bin/sh
# The ROM has no precompiled apps, and Android only compiles them after days of use. Compiles the ones used all the time,
# once per ROM version, one after the other. Not Google Play services and the Play Store: they need 900 MB of RAM.
# Apps that get opened start about 25% faster from their usage profile (speed-profile) than fully compiled (speed), but they
# need some use for that. So the second start of a ROM version compiles them again, now from their profile.
V="$(getprop ro.unica.timestamp)"
S="$(settings get global daros_speed)"
[ "$S" = "$V+" ] && exit 0
sleep 120
OPENED="com.android.settings com.samsung.android.dialer com.samsung.android.app.contacts com.sec.android.app.camera \
    com.sec.android.gallery3d com.sec.android.app.myfiles com.sec.android.app.clockpackage"
if [ "$S" = "$V" ]; then
    for p in $OPENED; do
        cmd package compile -m speed-profile -f "$p"
    done
    V="$V+"
else
    for p in com.android.systemui com.sec.android.app.launcher com.samsung.android.incallui com.samsung.android.honeyboard \
        com.android.phone $OPENED; do
        cmd package compile -m speed -f "$p"
    done
fi
settings put global daros_speed "$V"
