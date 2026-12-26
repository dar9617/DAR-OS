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

# The same for the blur behind the panel
UI_SMALI="$APKTOOL_DIR/system_ext/priv-app/SystemUI/SystemUI.apk/smali_classes5"
[ ! -d "$UI_SMALI" ] || ABORT "SystemUI.apk already has a fifth class file"
UI_SMALI+="/com/android/systemui/blur/ui/viewbinder"
EVAL "mkdir -p \"$UI_SMALI\"" || exit 1
EVAL "cp \"$MODPATH/DarBlur.smali\" \"$UI_SMALI\"" || exit 1

# Previews of the recent apps are black: the Mali r16 driver draws hardware bitmaps black with a DECAL shader.
# One UI Home already has a switch for chips like that, it only does not know this one.
SMALI_PATCH "system" "system/priv-app/TouchWizHome_2017/TouchWizHome_2017.apk" \
    "smali_classes2/com/honeyspace/common/Rune.smali" "return" \
    'access$getSUPPORT_DECAL_SHADER$cp()Z' 'false'

LOG "- Accepting HDMI screens in /system/system/bin/surfaceflinger"
EVAL "python3 \"$MODPATH/patch.py\" \"$WORK_DIR/system/system/bin/surfaceflinger\"" || ABORT "surfaceflinger does not match the patch"

# The rest is only for the S8+: the files in it were only checked on that phone.
[[ "$TARGET_CODENAME" != "dream2lte" ]] && return 0

# It now always draws at 1080x2220 and its panel enlarges that (target/dream2lte/patches/display). The "Screen resolution"
# page would only cost GPU time. The feature itself is added by unica/patches/product_feature, so it can only go here.
SET_FLOATING_FEATURE_CONFIG "SEC_FLOATING_FEATURE_COMMON_CONFIG_DYN_RESOLUTION_CONTROL" --delete
for c in "ScreenResolutionPreferenceController" "SecScreenResolutionSingleChoiceController"; do
    SMALI_PATCH "system" "system/priv-app/SecSettings/SecSettings.apk" \
        "smali_classes4/com/samsung/android/settings/display/controller/$c.smali" "return" 'getAvailabilityStatus()I' '3'
done

# The fingerprint sensor is on the back. One UI no longer knows such phones and sent people to the Side button.
# Languages without their own text here use the English one.
DECODE_APK "system" "system/priv-app/BiometricSetting/BiometricSetting.apk"
RES="$APKTOOL_DIR/system/priv-app/BiometricSetting/BiometricSetting.apk/res"
TEXT="string name=\"fingerprint_register_guide_side_key\""
grep -q "$TEXT" "$RES/values/strings.xml" && grep -q "$TEXT" "$RES/values-in/strings.xml" || ABORT "BiometricSetting.apk has another text"
sed -i "s|<$TEXT>.*|<$TEXT>The sensor is on the back of the phone, next to the camera.</string>|" "$RES/values/strings.xml"
sed -i "s|<$TEXT>.*|<$TEXT>Sensor ada di belakang ponsel, di sebelah kamera.</string>|" "$RES/values-in/strings.xml"
find "$RES" -path "*/values-*/strings.xml" ! -path "*/values-in/*" -exec sed -i "/$TEXT/d" {} +

# Mistakes in Samsung's camera driver
CAMERA_HAL="$WORK_DIR/vendor/lib/libexynoscamera3.so"
# ExynosCamera3::release(): the lists of pictures go first, then the manager that they still ask. The other way round
# the driver sometimes crashed when the camera closed.
HEX_PATCH "$CAMERA_HAL" \
    "d4f8900128b10168496888470020c4f89001206920b101684968884700202061606820b101684968884700206060204600f04bfa" \
    "204600f062fad4f8900128b10168496888470020c4f89001206920b101684968884700202061606820b101684968884700206060"
# ExynosCamera3::m_handlePreviewFrame(): the message about an empty picture asked that picture for its number
HEX_PATCH "$CAMERA_HAL" "fdf72cfd0746d7b11198" "fdf72cfd07461ae01198"
# ExynosCamera3::flush(): tell all workers to stop and wake them, then wait for them. Each one used to sleep out its
# 150 ms, one after the other: switching cameras or modes and leaving the camera takes 0.2 s less.
HEX_PATCH "$CAMERA_HAL" \
    "d5f8600220f068fed5f8640220f064fed5f8680220f060fed5f86c0220f05cfed5f85c0220f058fed5f8740220f054fed5f8780220f050fed5f89c0230b120f08bfd18b1d5f89c0220f046fe702455f8240008b1b3f748fc01348a2cf7d1" \
    "972455f824000168c968884701349f2cf7d1702455f8240008b1b3f765fc01348a2cf7d1972455f8240020f055fe01349f2cf8d1d5f89c0230b120f08dfd18b1d5f89c0220f048fe702455f8240008b1b3f74afc01348a2cf7d100bf00bf"

# Photo analysis: cleaning up after a model that this phone's AI library cannot load used an engine that was never made
HEX_PATCH "$WORK_DIR/vendor/lib64/libsnaplite_native.so" \
    "412000b0422000d0215436914298099160008052d7efff97600e41f9624e0094" \
    "06000014e00000b4674e00940500001460008052d7efff97600e41f9faffff17"
