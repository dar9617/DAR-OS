"""Fixes for SamsungCamera.apk (r9qxxx, 16.0.00.74), SystemUI.apk, services.jar and SecureFolder.apk (S901BXXSPGZK3), and surfaceflinger (b0sxxx).

The spots were found by Eend15 for the Galaxy S9 (Unofficial-Un1ca-9810, GPL-3.0).
Every pattern has to match the exact number of times, otherwise the build stops.
"""
import hashlib
import pathlib
import re
import sys

DEVICE = "Lcom/samsung/android/camera/core2/device/"
ERROR = "Lcom/samsung/android/camera/core2/exception/CamDeviceException$Type;"
PHOTO = "Lcom/sec/android/app/camera/shootingmode/photo/"
CORE2 = "smali*/com/samsung/android/camera/core2/"
CORE2_CLASS = "Lcom/samsung/android/camera/core2/"
APP = "smali*/com/sec/android/app/camera/"
UI = "smali*/com/android/systemui/"


def body(signature, code, count=1):
    """Replace a whole method: (pattern, replacement) for PATCHES."""
    return r"(?s)(\n\.method " + re.escape(signature) + r"\n).*?\n\.end method", lambda m: f"{m[1]}    .locals {count}\n\n{code}\n.end method"


def key(old, new):
    """The driver of the S8 knows the size lists by their Android names only, without them the camera cannot start."""
    return (CORE2 + "local/vendorkey/SemCameraCharacteristics.smali", 1, re.escape(f'"{old}"'), f'"{new}"')


def ssm(path, count, old, new):
    """Super slow-mo gets the screens of slow motion, its own ones need the 960 fps sensor of the S9."""
    return (APP + "shootingmode/" + path, count, re.escape("shootingmode/" + old + ";"), "shootingmode/" + new + ";")


# key == k0 || key.getName().charAt(0) != 's' ? result.get(key) : null
MISSING_KEYS = """    const/4 v0, 0x0

    if-eqz p0, :s8_end

    if-eqz p1, :s8_end

    sget-object v1, Lcom/samsung/android/camera/core2/local/vendorkey/SemCaptureResult;->k0:Landroid/hardware/camera2/CaptureResult$Key;

    if-eq v1, p1, :s8_get

    invoke-virtual {p1}, Landroid/hardware/camera2/CaptureResult$Key;->getName()Ljava/lang/String;

    move-result-object v1

    invoke-virtual {v1, v0}, Ljava/lang/String;->charAt(I)C

    move-result v1

    const/16 v2, 0x73

    if-ne v1, v2, :s8_get

    return-object v0

    :s8_get
    :s8_try
    invoke-virtual {p0, p1}, Landroid/hardware/camera2/CaptureResult;->get(Landroid/hardware/camera2/CaptureResult$Key;)Ljava/lang/Object;

    move-result-object v0
    :s8_try_end
    .catch Ljava/lang/Exception; {:s8_try .. :s8_try_end} :s8_catch

    :s8_end
    return-object v0

    :s8_catch
    move-exception p0

    return-object v0"""


PATCHES = {"SamsungCamera.apk": [
    # The driver may not provide a preview callback stream: skip it, do not shut the camera down.
    ("smali*/com/samsung/android/camera/core2/device/CamDeviceImpl.smali", 4,
     r"(if-lez v5, :(cond_\w+)\n\n    iget-object v0, p0, " + re.escape(DEVICE) + r"CamDeviceImpl;->[XY]:Landroid/media/ImageReader;\n)"
     r"\n    sget-object v1, " + re.escape(ERROR) + r"->NO_PREVIEW_IMAGE_READER:" + re.escape(ERROR) + r"\n"
     r"\n    invoke-static \{v0, v1\}, " + re.escape(DEVICE) + r"CamDeviceChecker;->a\(Ljava/lang/Object;" + re.escape(ERROR) + r"\)V\n",
     r"\1\n    if-eqz v0, :\2\n"),
    # No QR manager exists on slower phones, quick setting toasts used it anyway.
    ("smali*/com/sec/android/app/camera/shootingmode/photo/PhotoPresenter.smali", 2,
     r"(iget-object (v\d+), p0, " + PHOTO + r"PhotoPresenter;->mQrCodeDetectionManager:" + PHOTO + r"QrCodeDetectionManager;\n\n)"
     r"(    invoke-virtual \{\2\}, " + PHOTO + r"QrCodeDetectionManager;->restoreQrPopup\(\)V\n)",
     lambda m, n=iter(range(9)): (lambda i: f"{m[1]}    if-eqz {m[2]}, :s8_qr_{i}\n\n{m[3]}\n    :s8_qr_{i}\n")(next(n))),
    # Pro video: a quick setting without an icon gets an empty name.
    ("smali*/**/*.smali", 1,
     r"(    if-nez v1, :cond_\w+\n\n)(    new-instance p1, Ljava/lang/StringBuilder;\n\n    const-string v1, \"Cannot find resource ID:\")",
     r'\1    const-string v1, ""\n\n    return-object v1\n\n\2'),
    key("samsung.android.scaler.availablePreviewStreamConfigurations", "android.scaler.availableStreamConfigurations"),
    key("samsung.android.scaler.availablePictureStreamConfigurations", "android.scaler.availableStreamConfigurations"),
    key("samsung.android.scaler.availableMaxDigitalZoom", "android.scaler.availableMaxDigitalZoom"),
    # There is no Samsung list of video sizes either: all modes that record refused every size.
    *[(CORE2 + "maker/VideoMakerBase.smali", 1, *body(
        f"private static lambda$checkAvailableDeviceConfiguration${i}(Lcom/samsung/android/camera/core2/CamCapability;Landroid/view/Surface;)V",
        "    return-void")) for i in (0, 1)],
    (APP + "engine/core/CapabilityImpl.smali", 1, *body(
        "public isVideoResolutionSupported(Lcom/sec/android/app/camera/interfaces/Resolution;)Z", "    const/4 v0, 0x1\n\n    return v0")),
    # The first, partial report of every frame lacks the AE mode and the AF trigger here. The app threw it away and waited 5 seconds
    # for the focus before each photo. The full report has everything.
    (CORE2 + "maker/MakerBase.smali", 1, *body("public usePartialCaptureResult()Z", "    const/4 v0, 0x0\n\n    return v0")),
    # Selfies with beauty: the part that edits the photo was only made for newer drivers, so the photo got lost ("Camera failed").
    (CORE2 + "maker/ProcessingPhotoMakerBase.smali", 2,
     r"\n    if-eqz v0, :cond_\w+\n(\n    invoke-static \{\}, " + re.escape(CORE2_CLASS) + r"processor/PictureProcessorManager;->getInstance\(\)"
     + re.escape(CORE2_CLASS) + r"processor/ProcessorManagerInterface;\n\n    move-result-object v0\n\n    (?:iget-object v2, p0, |const/4 v2, 0x0\n))",
     r"\1"),
    # "meteringMode" (k0) is the only Samsung value the driver reports. The app asked for 17 others in every frame, each one an exception
    # and two lines in the log: a whole CPU core in slow motion.
    (CORE2 + "local/vendorkey/SemCaptureResult.smali", 1, *body(
        "public static a(Landroid/hardware/camera2/CaptureResult;Landroid/hardware/camera2/CaptureResult$Key;)Ljava/lang/Object;", MISSING_KEYS, 3)),
    (CORE2 + "local/vendorkey/SemCaptureRequest.smali", 1,
     r"(\n\.method public static b\(Landroid/hardware/camera2/CaptureRequest\$Builder;Landroid/hardware/camera2/CaptureRequest\$Key;\)Ljava/lang/Object;\n"
     r"(?:(?!\n\.end method)[\s\S])*?    move-exception p0\n)", r"\1\n    return-object v0\n"),
    # Panorama needs the horizontal view angle: 2 * atan(5.645 mm / 2 / 4.2 mm) = 67.8 degrees.
    (CORE2 + "CamCapability.smali", 1, *body("public final Q(F)F", "    const v0, 0x4287999a\n\n    return v0")),
    # Food: without the food finder (libFoodDetector) the frame starts in the middle and can be dragged.
    (CORE2 + "node/Node.smali", 1, *body("public dummyInitialize()V", "    return-void")),
    # 240 fps takes two streams only, preview (at 30 fps) and recorder. No third one for preview callbacks.
    (CORE2 + "CamCapability.smali", 1, *body(
        "public final w()Ljava/lang/Boolean;", "    sget-object v0, Ljava/lang/Boolean;->TRUE:Ljava/lang/Boolean;\n\n    return-object v0")),
    (CORE2 + "maker/SlowMotionVideoMakerBase.smali", 1, r"(const/16 p1, )0x3c\n", r"\g<1>0x1e\n"),
    # Super slow-mo at 240 fps, see DarSuperSlowPresenter.java.
    (APP + "engine/core/MakerBuilder.smali", 1, "->MAKER_SUPER_SLOW_MOTION_VIDEO:", "->MAKER_SLOW_MOTION_VIDEO:"),
    ssm("ShootingModeProviderImpl$1.smali", 2, "superslowmotion/SuperSlowMotionView", "slowmotion/SlowMotionView"),
    ssm("ShootingModeProviderImpl$1.smali", 2, "superslowmotion/SuperSlowMotionPresenter", "slowmotion/DarSuperSlowPresenter"),
    ssm("ShootingModeProviderImpl$1.smali", 1, "superslowmotion/SuperSlowMotionContract$View", "slowmotion/SlowMotionContract$View"),
    ssm("ShootingModeQuickSettingControllerFactory$1.smali", 2, "superslowmotion/SuperSlowMotionQuickSettingController", "slowmotion/SlowMotionQuickSettingController"),
    ssm("ShootingModeZoomControllerFactory$1.smali", 2, "superslowmotion/SuperSlowMotionZoomController", "slowmotion/SlowMotionZoomController"),
    ssm("feature/a.smali", 2, "feature/SuperSlowMotionFeature", "feature/SlowMotionFeature"),
    # Its stop button is the one of slow motion (0x13), it has none of its own (0x11).
    (APP + "layer/keyscreen/centerbutton/CenterButtonView$11.smali", 1, r"(const/16 v9, )0x11\n", r"\g<1>0x13\n"),
], "SystemUI.apk": [
    # Pop-ups (and edge lighting) are on until the user turns them off, also when the setting was never written.
    ("smali*/com/android/systemui/statusbar/notification/interruption/NotificationInterruptStateProviderImpl$1.smali", 1,
     r"(const-string v1, \"heads_up_notifications_enabled\"\n\n    const/4 v2, 0x0\n\n)    invoke-interface \{p1, v1, v2\}",
     r"\1    const/4 v3, 0x1\n\n    invoke-interface {p1, v1, v3}"),
    # Home screens for the cover of a Flip. DeX asks for a second home screen, finds these too and
    # then lets the user choose every time a monitor is connected.
    ("AndroidManifest.xml", 2,
     r'<activity (?=[^>]*android:name="com\.android\.systemui\.(?:cover\.CoverHomeActivity|subscreen\.SubHomeActivity)")',
     '<activity android:enabled="false" '),
    # A loose HDMI adapter takes the monitor away while DeX is starting. SystemUI crashed on the missing screen, now it goes on.
    ("smali*/com/android/systemui/statusbar/CommandQueue$H.smali", 1,
     r"(    invoke-interface \{v0, v2\}, Lcom/android/systemui/statusbar/CommandQueue\$Callbacks;->onDisplayAddSystemDecorations\(I\)V\n)"
     r"(\n    add-int/lit8 v1, v1, 0x1\n\n    goto(?:/\d+)? :\w+\n)",
     r"    :s8_try\n\1    :s8_try_end\n    .catch Ljava/lang/RuntimeException; {:s8_try .. :s8_try_end} :s8_catch\n\n    :s8_next\2\n    :s8_catch\n"
     r'    move-exception v0\n\n    const-string v2, "CommandQueue"\n\n    invoke-static {v2, v0}, '
     r"Landroid/util/Log;->w(Ljava/lang/String;Ljava/lang/Throwable;)I\n\n    goto/32 :s8_next\n"),
    # Whenever a part of the panel moved, appeared or went away, Samsung wrote down which code had asked for it. Nobody reads that,
    # and looking it up delayed the first picture of the panel.
    *[(UI + path + ".smali", 1, r"    invoke-static \{.*\}, Landroid/os/Debug;->getCallers\(.*\n\n    move-result-object (\w+)\n", r'    const-string \1, ""\n')
      for path in ("log/QuickPanelLogger", "statusbar/policy/QSClockIndicatorView", "statusbar/phone/fragment/CollapsedStatusBarFragment")],
    (UI + "qs/animator/QSAnimView.smali", 2,
     r"(\n\.method public set(?:Alpha\(F\)|Visibility\(I\))V\n    \.locals 3\n\n)(?:(?!\n\.end method)[\s\S])*?->addState\(FILjava/lang/String;\)V\n\n", r"\1"),
    # The blurred picture behind the panel comes from a thread of its own, see DarBlur.java. The panel no longer waits for it.
    (UI + "blur/ui/viewbinder/SecCapturedBlurContainerBinder$1$1$3.smali", 1,
     r"(    check-cast p1, (Lcom/android/systemui/blur/di/SecPanelBlurBinding\$BlurType;)\n\n)"
     r"(    iget-object v0, p0, .*->this\$0:(.*)\n\n)(?=    iget-object v0, v0, .*->view:)",
     r"\1\3    invoke-static {v0, p1}, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->request(\4\2)Z\n\n    move-result v0\n\n"
     r"    if-eqz v0, :s8_blur\n\n    sget-object p0, Lkotlin/Unit;->INSTANCE:Lkotlin/Unit;\n\n    return-object p0\n\n    :s8_blur\n\3"),
], "services.jar": [
    # The same for the wallpaper of the monitor, there all of Android restarted.
    ("smali*/com/android/server/wallpaper/WallpaperManagerService$LocalService.smali", 1,
     r"(\n\.method public final onDisplayAddSystemDecorations\(I\)V\n(?:(?!\n\.end method)[\s\S])*?->getDisplay\(I\)Landroid/view/Display;\n\n    move-result-object v0\n)",
     r"\1\n    if-nez v0, :s8_display\n\n    monitor-exit v1\n\n    return-void\n\n    :s8_display\n"),
    # The screen stays black until the light sensor has given its first value. Android took that one from the colour sensor, which
    # needs 279 ms on this phone, and changed to the plain sensor (154 ms) afterwards. The plain one from the start: the screen
    # is visible 163 ms after the power button instead of 300 ms.
    ("smali*/com/android/server/display/AutomaticBrightnessController.smali", 1, r"(    const v\d+, )0x10033\n", r"\g<1>0x5\n"),
], "SecureFolder.apk": [
    # The lock type page asks a service for "DeX on PC", which One UI 8 no longer has. Without the service it crashes.
    ("smali*/com/samsung/knox/settings/securefolder/preference/data/preference/LockTypePreferenceData.smali", 1,
     r"(?s)(\.method private final isDexOnPcMode\(Landroid/content/Context;\)Z\n).*?\n\.end method",
     r"\1    .locals 1\n\n    const/4 v0, 0x0\n\n    return v0\n.end method"),
]}

# The display driver numbers an HDMI screen 256 and cannot name its port, so surfaceflinger gives it
# port 0, the phone's own screen, and drops it: no DeX over a cable. Take the port from the number (256 >> 8).
SURFACEFLINGER = "7dcb45d97b55230a5905dc39e7697f61f41080bc6a53f1a8db4bed8dd242f8b6"
EXTERNAL_DISPLAY = [
    (0x44D9D0, "f7feff97", "59290e94"),                                  # bl 0x7d7f34 instead of 0x44d5ac
    (0x7D7F34, "00" * 12, "887e0853e87300399cd5f117"),                   # lsr w8, w20, #8; strb w8, [sp, #0x1c]; b 0x44d5ac
]


def surfaceflinger(path):
    data = bytearray(path.read_bytes())
    if hashlib.sha256(data).hexdigest() != SURFACEFLINGER:
        sys.exit("unknown surfaceflinger, find the new offsets first")
    for offset, old, new in EXTERNAL_DISPLAY:
        old, new = bytes.fromhex(old), bytes.fromhex(new)
        if data[offset:offset + len(old)] != old:
            sys.exit(f"unexpected bytes at {offset:#x}")
        data[offset:offset + len(new)] = new
    path.write_bytes(data)


def main(root):
    if pathlib.Path(root).name == "surfaceflinger":
        return surfaceflinger(pathlib.Path(root))
    for pattern, want, old, new in PATCHES[pathlib.Path(root).name]:
        done = 0
        for f in sorted(set(pathlib.Path(root).glob(pattern))):
            text = f.read_text()
            text, n = re.subn(old, new, text)
            if n:
                f.write_text(text)
                done += n
        if done != want:
            sys.exit(f"{pattern}: expected {want} matches, found {done}")


if __name__ == "__main__":
    main(sys.argv[1])
