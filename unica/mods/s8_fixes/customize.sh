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
for f in "system/priv-app/SamsungCamera/SamsungCamera.apk" "system_ext/priv-app/SystemUI/SystemUI.apk" \
    "system/priv-app/SecureFolder/SecureFolder.apk"; do
    LOG "- Fixing ${f##*/}"
    EVAL "python3 \"$MODPATH/patch.py\" \"$APKTOOL_DIR/$f\"" || ABORT "$f does not match the patches"
done

LOG "- Accepting HDMI screens in /system/system/bin/surfaceflinger"
EVAL "python3 \"$MODPATH/patch.py\" \"$WORK_DIR/system/system/bin/surfaceflinger\"" || ABORT "surfaceflinger does not match the patch"
