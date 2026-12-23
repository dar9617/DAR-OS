"""Smali fixes for SamsungCamera.apk (r9qxxx, 16.0.00.74) and SystemUI.apk (S901BXXSPGZK3).

The spots were found by Eend15 for the Galaxy S9 (Unofficial-Un1ca-9810, GPL-3.0).
Every pattern has to match the exact number of times, otherwise the build stops.
"""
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
]}


def main(root):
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
