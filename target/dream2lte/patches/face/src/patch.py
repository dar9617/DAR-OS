"""Fits One UI 8's face service to the Galaxy S8+. python3 patch.py <vendor/lib64>"""
import sys

PATCHES = {
    # The name that libsecfr_engine.c gives the One UI 8 engine
    "libsecfr_engnew.so": [(None, b"\0libsecfr_engine.so\0", b"\0libsecfr_engnew.so\0")],
    "libsecfr_model.so": [
        # get_chipset() does not know the Exynos 8895: return 7, a chip whose face camera is an ordinary 640x480 front camera
        (0xC030, "ffc303d1fd7b0ca9", "e0008052c0035fd6"),
        # The frame rate asked for is 8 to 30, which the S8+ camera does not list; 7 to 30 it does
        (0x136D8, "080180d2", "e80080d2"),
    ],
    "libFaceService.so": [
        # The S8+ camera lacks a few of Samsung's newer camera settings: go on with the next one instead of giving up
        (0x61338, "60ffff34", "fbffff17"),
        (0x62844, "c0030035", "1f2003d5"),
        # It does not say how bright a picture is either: go on with 0 (only the One UI 8 engine reads it) instead of aborting
        (0x45FB0, "205d0036", "1f2003d5"),
    ],
}

for name, edits in PATCHES.items():
    path = f"{sys.argv[1]}/{name}"
    data = bytearray(open(path, "rb").read())
    for at, old, new in edits:
        if at is None:
            assert data.count(old) == 1, f"{name}: {old!r}"
            at = data.index(old)
        else:
            old, new = bytes.fromhex(old), bytes.fromhex(new)
        assert data[at:at + len(old)] == old and len(old) == len(new), f"{name}: {at:#x} is {data[at:at + len(old)].hex()}"
        data[at:at + len(new)] = new
    open(path, "wb").write(data)
