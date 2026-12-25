#!/usr/bin/env python3
"""Let the S8+ panel chip enlarge the 1080x2220 picture, as Samsung's own ROM does.

Usage: panel_scaler.py <vendor/lib64/libexynosdisplay.so>

The code is dsu.c next to this file. It goes into getDisplayConfigsFromDPU(), whose body this
kernel never reaches (it lacks that ioctl), and three calls to ioctl() are pointed at it. Rebuild:
  aarch64-linux-android30-clang -Os -c -fPIC -ffreestanding -fno-builtin -fno-stack-protector \
    -fno-unwind-tables -fno-asynchronous-unwind-tables -mbranch-protection=none \
    -fno-vectorize -fno-slp-vectorize -fomit-frame-pointer dsu.c
  llvm-objcopy -O binary --only-section=.text dsu.o dsu.bin
"""
import hashlib
import struct
import sys

SHA256 = "4bd2d805eaa12eeee3a1d4e13ce06c2f73f8218b417cdbc9564ccef17a1e44f2"
IOCTL_PLT = 0x8A650
FAILED = 0x7B210                    # getDisplayConfigsFromDPU(): "not supported" path
CHECK = 0x7AF38                     # tbnz w0, #31, FAILED
CAVE = 0x7AF3C                      # from here to FAILED is unreachable once CHECK always jumps
CALLS = (0x7A800, 0x79138, 0x79DB0) # screen size query, normal frame, blank frame
CODE = bytes.fromhex("""
08c08852e90302aa3f00086b41020054007c409301c08852e20309aaa8038052010000d4c00500b5280140b9
1f811671c1050054280540b91f412e7161050054088780d2e0031f2a8815c1f2280100f9c0035fd6fd0f1ff8
ffc319d1e8031faaea2300911f7d05f1680000542b7968b802000014eb031f2a4b7928b8080500911f6906f1
01ffff54088780528b15815221da8852e89b05b948008052007c4093eb9f05b9e223009101cda872e8a305b9
a8038052ea031faa010000d4e82300910b696ab82b692ab84a1100915f0116f181ffff54ffc31991fd0741f8
1f0000f100a09f5ac0035fd6e0031f2ac0035fd6
""")


def branch(op, src, dst):
    return struct.pack("<I", op | ((dst - src) >> 2 & 0x3FFFFFF))


def main(path):
    lib = bytearray(open(path, "rb").read())
    assert hashlib.sha256(lib).hexdigest() == SHA256, "unknown libexynosdisplay.so, check the offsets"
    assert lib[CHECK:CHECK + 4] == struct.pack("<I", 0x37F816C0), "unexpected code at the check"
    assert CAVE + len(CODE) <= FAILED
    lib[CHECK:CHECK + 4] = branch(0x14000000, CHECK, FAILED)
    lib[CAVE:CAVE + len(CODE)] = CODE
    for at in CALLS:
        assert lib[at:at + 4] == branch(0x94000000, at, IOCTL_PLT), hex(at)
        lib[at:at + 4] = branch(0x94000000, at, CAVE)
    open(path, "wb").write(lib)
    print("Panel scaler enabled in", path)


if __name__ == "__main__":
    main(sys.argv[1])
