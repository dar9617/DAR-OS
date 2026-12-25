#!/system/bin/sh
# The ROM has no precompiled apps, and Android only compiles them after days of use. Compiles the ones used all the time,
# once per ROM version, one after the other. Not Google Play services and the Play Store: they need 900 MB of RAM.
V="$(getprop ro.unica.timestamp)"
[ "$(settings get global daros_speed)" = "$V" ] && exit 0
sleep 120
for p in com.android.systemui com.sec.android.app.launcher com.android.settings com.samsung.android.dialer \
    com.samsung.android.incallui com.samsung.android.app.contacts com.samsung.android.honeyboard com.android.phone \
    com.sec.android.app.camera com.sec.android.gallery3d com.sec.android.app.myfiles com.sec.android.app.clockpackage; do
    cmd package compile -m speed -f "$p"
done
settings put global daros_speed "$V"
