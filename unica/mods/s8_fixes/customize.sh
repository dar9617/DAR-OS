if [[ "$TARGET_PLATFORM" != "exynos8895" ]]; then
    LOG "\033[0;33m! Nothing to do\033[0m"
    return 0
fi

# "Shot suggestions" loads these, the S22 firmware does not have them
ADD_TO_WORK_DIR "a73xqxx" "system" "system/etc/public.libraries-polarr.txt" 0 0 644 "u:object_r:system_file:s0"
for f in "libBestComposition" "libFeature" "libPolarrSnap" "libTracking" "libYuv"; do
    ADD_TO_WORK_DIR "a73xqxx" "system" "system/lib64/$f.polarr.so" 0 0 644 "u:object_r:system_lib_file:s0"
done

DECODE_APK "system" "system/priv-app/SamsungCamera/SamsungCamera.apk"
DECODE_APK "system_ext" "priv-app/SystemUI/SystemUI.apk"
DECODE_APK "system" "system/priv-app/SecureFolder/SecureFolder.apk"
DECODE_APK "system" "system/framework/services.jar"
for f in "system/priv-app/SamsungCamera/SamsungCamera.apk" "system_ext/priv-app/SystemUI/SystemUI.apk" \
    "system/priv-app/SecureFolder/SecureFolder.apk" "system/framework/services.jar"; do
    LOG "- Fixing ${f##*/}"
    EVAL "python3 \"$MODPATH/patch.py\" \"$APKTOOL_DIR/$f\"" || ABORT "$f does not match the patches"
done

# Super slow-mo (built from the .java next to it), in a file of its own: the others are full
CAMERA_SMALI="$APKTOOL_DIR/system/priv-app/SamsungCamera/SamsungCamera.apk/smali_classes5"
[ ! -d "$CAMERA_SMALI" ] || ABORT "SamsungCamera.apk already has a fifth class file"
CAMERA_SMALI+="/com/sec/android/app/camera/shootingmode/slowmotion"
EVAL "mkdir -p \"$CAMERA_SMALI\"" || exit 1
EVAL "cp \"$MODPATH/DarSuperSlowPresenter.smali\" \"$CAMERA_SMALI\"" || exit 1

# Previews of the recent apps are black: the Mali r16 driver draws hardware bitmaps black with a DECAL shader.
# One UI Home already has a switch for chips like that, it only does not know this one.
SMALI_PATCH "system" "system/priv-app/TouchWizHome_2017/TouchWizHome_2017.apk" \
    "smali_classes2/com/honeyspace/common/Rune.smali" "return" \
    'access$getSUPPORT_DECAL_SHADER$cp()Z' 'false'

LOG "- Accepting HDMI screens in /system/system/bin/surfaceflinger"
EVAL "python3 \"$MODPATH/patch.py\" \"$WORK_DIR/system/system/bin/surfaceflinger\"" || ABORT "surfaceflinger does not match the patch"
