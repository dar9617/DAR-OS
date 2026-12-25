#!/usr/bin/env python3
"""Put Samsung's own GPU table back into the device tree of the kernel image.

The custom kernel holds the big cores at 1.7 GHz whenever the GPU is on, so during every animation,
scroll and app launch. Stock has no limit up to 385 MHz and 2.0 GHz above it. Same size, edited in place."""
import struct
import sys

# clock, down, up, stay, memory, little cores (minimum), big cores (maximum, 0 = none)
STOCK = (839000, 98, 100, 1, 1794000, 1690000, 0,
         764000, 98, 100, 1, 1794000, 1690000, 0,
         683000, 98, 100, 1, 1794000, 1690000, 0,
         572000, 78, 99, 1, 1794000, 1690000, 0,
         546000, 78, 99, 1, 1794000, 1690000, 2002000,
         455000, 78, 85, 1, 1540000, 1456000, 2002000,
         385000, 78, 85, 1, 1352000, 1248000, 0,
         338000, 78, 85, 1, 1014000, 949000, 0,
         260000, 78, 85, 1, 421000, 0, 0)


def patch(image):
    new, pos, done = struct.pack(">%dI" % len(STOCK), *STOCK), 0, 0
    while (pos := image.find(b"DTBH", pos)) >= 0:
        for i in range(struct.unpack_from("<I", image, pos + 8)[0]):
            tree = pos + struct.unpack_from("<I", image, pos + 12 + 32 * i + 20)[0]
            assert image[tree:tree + 4] == b"\xd0\x0d\xfe\xed", "not a device tree"
            strings, = struct.unpack_from(">I", image, tree + 12)
            size, = struct.unpack_from(">I", image, tree + 32)
            name = image.index(b"\0gpu_dvfs_table\0", tree + strings, tree + strings + size) + 1 - tree - strings
            at = image.index(struct.pack(">3I", 3, len(new), name), tree, tree + strings) + 12
            old = struct.unpack_from(">%dI" % len(STOCK), image, at)
            assert all(a == b for j, (a, b) in enumerate(zip(old, STOCK)) if j % 7 < 5), "unexpected table"
            image[at:at + len(new)] = new
            done += 1
        pos += 4
    assert done, "no device tree found"
    return done


if __name__ == "__main__":
    with open(sys.argv[1], "r+b") as f:
        data = bytearray(f.read())
        print("GPU table restored in", patch(data), "device tree(s)")
        f.seek(0)
        f.write(data)
