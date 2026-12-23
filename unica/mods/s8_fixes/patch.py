"""Fixes for SamsungCamera.apk (r9qxxx, 16.0.00.74), SystemUI.apk and SecureFolder.apk (S901BXXSPGZK3), and surfaceflinger (b0sxxx).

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
], "SystemUI.apk": [
    # Pop-ups (and edge lighting) are on until the user turns them off, also when the setting was never written.
    ("smali*/com/android/systemui/statusbar/notification/interruption/NotificationInterruptStateProviderImpl$1.smali", 1,
     r"(const-string v1, \"heads_up_notifications_enabled\"\n\n    const/4 v2, 0x0\n\n)    invoke-interface \{p1, v1, v2\}",
     r"\1    const/4 v3, 0x1\n\n    invoke-interface {p1, v1, v3}"),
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
