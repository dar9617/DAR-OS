#!/usr/bin/env python3
"""Reads a version 15 QMG file back.

    check.py file.qmg              every stream must end exactly where its header says
    check.py file.qmg frames.raw   and every pixel must equal the RGB565 frames

The first form also works on Samsung's own files, which shows that the format is
understood. Their small colour steps need Samsung's table, so those pixels are
not compared.
"""
import struct
import sys
from array import array


class Bits:
    def __init__(self, data, start, end):
        self.size = (end - start) * 8
        self.pos = 0
        self.data, self.start = data, start

    def get(self, n):
        p = self.pos
        self.pos = p + n
        assert self.pos <= self.size, "stream too short"
        a = self.start + (p >> 3)
        w = int.from_bytes(self.data[a : a + 4].ljust(4, b"\0"), "big")
        return (w >> (32 - (p & 7) - n)) & ((1 << n) - 1)

    def done(self):
        assert self.size - self.pos < 32, f"{self.size - self.pos} bits left"


def check(path, raw=None):
    data = open(path, "rb").read()
    frames = open(raw, "rb") if raw else None
    off = n = 0
    cur = None
    while off < len(data):
        magic, ver, f4, f5, w, h, _, _, size, count, index, delay, _, c1, c2 = struct.unpack_from(
            "<2sHBBHHBBIHHHHII", data, off
        )
        assert magic == b"QM" and ver == 15 and f4 == 0x80 and index == n + 1
        size *= 4 if n == 0 else 1
        assert off + size <= len(data) and w % 4 == h % 4 == 0
        cur = cur or array("H", bytes(w * h * 2))
        prev = cur[:]
        ctl = Bits(data, off + 32, off + c1)
        side = off + c1

        def u16():
            nonlocal side
            side += 2
            assert side <= off + size, "side data too short"
            return data[side - 2] | data[side - 1] << 8

        def fill(p):
            for q in range(p, p + 4 * w, w):
                cur[q : q + 4] = array("H", [cur[q - 1]]) * 4

        def pixels(p, src, d, same, code):
            for i in range(16):
                q = p + (i >> 2) * w + (i & 3)
                if same(i):
                    cur[q] = src[q + d]
                else:
                    k = code()
                    if k == 7:
                        cur[q] = u16()
                    else:
                        assert not raw, "table step in our own file"
                        ctl.get(k + 1)

        step = (-1, -w, -w - 1)
        if n == 0:
            codes = Bits(data, off + c1, off + c2)
            side = off + c2 + (0x600 if f5 & 0x10 else 0)
            for y in range(0, h, 4):
                for x in range(0, w, 4):
                    m = ctl.get(2)
                    if m == 3:
                        fill(y * w + x)
                    else:
                        b = u16()
                        pixels(y * w + x, cur, step[m], lambda i: b >> i & 1, lambda: codes.get(3))
            codes.done()
        else:
            assert w % 16 in (0, 8)
            for y in range(0, h, 16):
                rows = range(y, min(y + 16, h), 4)
                for x in range(0, w & ~15, 16):
                    inter = ctl.get(1)
                    if inter and ctl.get(1):
                        continue
                    move = 0
                    if inter and not ctl.get(1):
                        dx, dy = ctl.get(8) - 127, ctl.get(7) - 63
                        move = dy * w + dx
                        if ctl.get(1):
                            for r in range(y, min(y + 16, h)):
                                p = r * w + x
                                cur[p : p + 16] = prev[p + move : p + move + 16]
                            continue
                    for sy in rows:
                        for sx in range(x, x + 16, 4):
                            p = sy * w + sx
                            m = ctl.get(3 if inter else 2)
                            if m == 3:
                                fill(p)
                            elif m == 5:
                                pass
                            elif m == 7:
                                for q in range(p, p + 4 * w, w):
                                    cur[q : q + 4] = prev[q + move : q + move + 4]
                            else:
                                src, d = (cur, step[m]) if m < 3 else (prev, move if m == 6 else 0)
                                pixels(p, src, d, lambda i: ctl.get(1), lambda: ctl.get(3))
                if w % 16 and not ctl.get(1):
                    for sy in rows:
                        for sx in range(w & ~15, w, 4):
                            m = ctl.get(2)
                            if m == 3:
                                fill(sy * w + sx)
                            else:
                                pixels(sy * w + sx, cur, step[m], lambda i: ctl.get(1), lambda: ctl.get(3))
        ctl.done()
        assert off + size - side < 4, f"{off + size - side} side bytes left"
        if frames:
            assert frames.read(w * h * 2) == cur.tobytes(), f"frame {n} differs"
        off += size
        n += 1
    assert n == count and (not frames or not frames.read(1))
    print(f"{path}: {w}x{h}, {n} frames, delay {delay}, {'every pixel matches' if raw else 'reads cleanly'}")


if __name__ == "__main__":
    check(*sys.argv[1:])
