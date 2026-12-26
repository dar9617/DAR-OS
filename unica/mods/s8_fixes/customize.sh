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
# The camera app uses sizes that the driver can make but does not announce: full-screen (18.5:9) pictures, 1:1 photos of
# the front camera, 1:1 videos of the back camera. The picture froze. They take the place of sizes that nobody uses, in
# both lists (preview, photo):
# back 3984x2988 -> 4032x1960, 2048x1152 -> 2224x1080, 2976x2976 -> 1440x1440
# front 2592x1458 -> 3264x1592, 2048x1536 -> 2224x1080, 1936x1936 -> 2448x2448
HEX_PATCH "$CAMERA_HAL" \
    "10050000d0040000f003000001000000f0030000f4020000f0030000f4020000f0030000f4020000f0030000f4020000f0030000f4020000c00f0000d00b000001000000c00f0000dc08000000000000d00b0000d00b000002000000900f0000ac0b000001000000c00c00009009000001000000c00c00002c07000000000000a00b0000a00b000002000000400b00007008000001000000000a0000a005000000000000700800007008000002000000000800008004000000000000" \
    "10050000d0040000f003000001000000f0030000f4020000f0030000f4020000f0030000f4020000f0030000f4020000f0030000f4020000c00f0000d00b000001000000c00f0000dc08000000000000d00b0000d00b000002000000c00f0000a807000008000000c00c00009009000001000000c00c00002c07000000000000a0050000a005000002000000400b00007008000001000000000a0000a005000000000000700800007008000002000000b00800003804000008000000"
HEX_PATCH "$CAMERA_HAL" \
    "900f0000ac0b000001000000c00c00009009000001000000c00c00002c07000000000000a00b0000a00b000002000000400b00007008000001000000000a0000a005000000000000700800007008000002000000000800008004000000000000800700003804000000000000a0050000380400000100000040040000400400000200000000050000d00200000000000020040000c002000003000000000400000003000001000000c0030000d00200000100000020030000c201000000000000d0020000d002000002000000d0020000e00100000300000080020000e00100000100000060010000200100000600000040010000f000000001000000000f00007008000000000000c00c00002c07000000000000000a0000a005000000000000b008000038040000" \
    "c00f0000a807000008000000c00c00009009000001000000c00c00002c07000000000000a0050000a005000002000000400b00007008000001000000000a0000a005000000000000700800007008000002000000b00800003804000008000000800700003804000000000000a0050000380400000100000040040000400400000200000000050000d00200000000000020040000c002000003000000000400000003000001000000c0030000d00200000100000020030000c201000000000000d0020000d002000002000000d0020000e00100000300000080020000e00100000100000060010000200100000600000040010000f000000001000000000f00007008000000000000c00c00002c07000000000000000a0000a005000000000000b008000038040000"
HEX_PATCH "$CAMERA_HAL" \
    "c0030000c00c00009009000001000000c00c00002c07000000000000200a00009807000001000000200a0000b205000000000000000a0000a005000000000000000800000006000001000000900700009007000002000000" \
    "c0030000c00c00009009000001000000c00c00002c07000000000000200a00009807000001000000c00c00003806000008000000000a0000a005000000000000b00800003804000008000000900900009009000002000000"
HEX_PATCH "$CAMERA_HAL" \
    "06000000c00c00009009000001000000c00c00002c07000000000000200a00009807000001000000200a0000b205000000000000000a0000a005000000000000000800000006000001000000900700009007000002000000" \
    "06000000c00c00009009000001000000c00c00002c07000000000000200a00009807000001000000c00c00003806000008000000000a0000a005000000000000b00800003804000008000000900900009009000002000000"
# 4K video of the back camera failed for the same reason ("Unknown error occurred"): 1056x704 -> 3840x2160
HEX_PATCH "$CAMERA_HAL" \
    "08000000800700003804000000000000a0050000380400000100000040040000400400000200000000050000d00200000000000020040000c002000003000000000400000003000001000000c0030000d00200000100000020030000c201000000000000d0020000d002000002000000d0020000e00100000300000080020000e00100000100000060010000200100000600000040010000f00000000100000000010000" \
    "08000000800700003804000000000000a0050000380400000100000040040000400400000200000000050000d002000000000000000f00007008000000000000000400000003000001000000c0030000d00200000100000020030000c201000000000000d0020000d002000002000000d0020000e00100000300000080020000e00100000100000060010000200100000600000040010000f00000000100000000010000"
# ExynosCamera3FrameFactoryPreview::initPipes(): the back sensor makes 60 pictures per second only at 4032x2268. The driver
# asked for 4032x3024, was refused, and the camera app hung in FHD 60. A message for the log makes room for the choice.
HEX_PATCH "$CAMERA_HAL" \
    "40f26920636802903848009778440190042008f06bf843f654450020cde90600cde90400c0f2070560590168cb6b07a906aa9847605905a904aaf6f7b9f8" \
    "43f65445c0f207056659304605a904aaf6f7cef848f29c4131440a68b2f57c6f07d1049b40f6d0323c2b08bf40f6dc024a6007a906aa3046f7f700fb00bf"
# m_getPreviewSizeList() and getPictureBayerCropSize(): every row of the size table says 4032x3024. When initPipes() above
# chose 2268 lines, the rows follow, and photos taken while recording are cut from 4032x2268 too. Two messages for tables
# that this sensor has make room.
HEX_PATCH "$CAMERA_HAL" \
    "40f2a131c36a094a303002910649009006207a44794401910449794411f0cdf9" \
    "00200ee048f2a0457d59a5f6dc0515b1b34203f0878503f02abe00bf00bf00bf"
HEX_PATCH "$CAMERA_HAL" \
    "002077e048f2d0502258d2f8181619b348f2ac46d2f8ec25a1598a4227dd2718204600f0b4f8811e022935d23868d0f80816d9b3d0f83c06c0b3012907db002203461f6827b12c3301328a42f9db00222c2102fb0100c9e740f2c130e36a2d492e4a02902b4879447a44784439e040f2c530e36a234a0391214902901f4879447a447844019004f130000090062011f066f96ff015002de0c8b93968a0192c220068d1f8181600fb02109fe740f2d530e36a1549164a0290134879447a447844019004f130000090062011f048f9" \
    "55e077e048f2d0502258d2f8181619b348f2ac46d2f8ec25a1598a4227dd2718204600f0b4f8811e022935d23868d0f80816d9b3d0f83c06c0b3012907db002203461f6827b12c3301328a42f9db00222c2102fb0100c9e739e0aa602a61aa612a62aa6246e000bf00bf00bf00bf40f2c530e36a234a0391214902901f4879447a447844019004f130000090062011f066f96ff015002de0c8b93968a0192c220068d1f8181600fb02109fe70fe048f2a042a2586968002040f6dc039a4219d1b1f57c6f16d1c8e700bf00bf00bf"
HEX_PATCH "$CAMERA_HAL" \
    "48f2b843d0f8f065fb589e4240f3ab8048f2ac46be59b34240f0a580" \
    "48f2b843d0f8f065fb589e4240f3ab8048f2ac46be59fcf771ba00bf"

# Photo analysis: cleaning up after a model that this phone's AI library cannot load used an engine that was never made
HEX_PATCH "$WORK_DIR/vendor/lib64/libsnaplite_native.so" \
    "412000b0422000d0215436914298099160008052d7efff97600e41f9624e0094" \
    "06000014e00000b4674e00940500001460008052d7efff97600e41f9faffff17"
