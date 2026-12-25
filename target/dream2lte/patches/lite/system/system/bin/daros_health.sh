#!/system/bin/sh
# Android 16 only lets Samsung Health read the heart rate with the health.* permissions, and on this ROM its own request
# screen can close without granting them. Grants them once, when the app is first seen; later changes by the user stay.
APP=com.sec.android.app.shealth
[ "$(settings get global daros_health)" = 1 ] && exit 0
pm path $APP > /dev/null 2>&1 || exit 0
for p in BODY_SENSORS ACTIVITY_RECOGNITION health.READ_HEART_RATE health.WRITE_HEART_RATE \
    health.READ_OXYGEN_SATURATION health.WRITE_OXYGEN_SATURATION; do
    pm grant $APP android.permission.$p
done
settings put global daros_health 1
