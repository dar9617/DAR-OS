#!/usr/bin/env python3
"""Fits Samsung's list of framework code to compile (boot-image.prof) to the patched framework.

The list names methods by their number in the original .dex files, so patching a jar makes it useless. Without a list
Android compiles none of the framework, and every app then runs it interpreted. Usage:
    remap_profile.py <original profile> <original framework dir> <patched framework dir> <new profile>
"""
import struct
import sys
import zipfile
import zlib

HOT = 1


class Dex:
    def __init__(self, b, checksum):
        self.checksum = checksum
        u = lambda o: struct.unpack_from("<I", b, o)[0]
        strings, types, protos, methods = ((u(o), u(o + 4)) for o in (0x38, 0x40, 0x48, 0x58))

        def string(i):
            o = u(strings[1] + 4 * i)
            while b[o] & 0x80:  # length, not needed: strings end with a zero
                o += 1
            return b[o + 1:b.index(0, o + 1)]

        self.types = [string(u(types[1] + 4 * i)) for i in range(types[0])]
        proto = []
        for i in range(protos[0]):
            _, ret, params = struct.unpack_from("<III", b, protos[1] + 12 * i)
            args = struct.unpack_from("<%dH" % u(params), b, params + 4) if params else ()
            proto.append((self.types[ret],) + tuple(self.types[a] for a in args))
        self.methods = []
        for i in range(methods[0]):
            c, p, n = struct.unpack_from("<HHI", b, methods[1] + 8 * i)
            self.methods.append((self.types[c], string(n), proto[p]))


def load(folder, key):
    jar, _, entry = key.partition("!")
    try:
        with zipfile.ZipFile(f"{folder}/{jar}") as z:
            i = z.getinfo(entry or "classes.dex")
            return Dex(z.read(i), i.CRC)
    except (FileNotFoundError, KeyError):
        return None  # belongs to an apex, those are not patched


def parse(b):
    assert b[:4] == b"pro\0" and b[4:8] in (b"015\0", b"016\0"), "unknown profile format"
    sec = {}
    for i in range(struct.unpack_from("<I", b, 8)[0]):
        kind, off, size, inflated = struct.unpack_from("<4I", b, 12 + 16 * i)
        d = b[off:off + size]
        sec[kind] = zlib.decompress(d) if inflated else d
        assert not inflated or len(sec[kind]) == inflated
    assert set(sec) <= {0, 1, 2, 3}, "unknown profile section"

    d, o, dexes = sec[0], 2, []
    for _ in range(struct.unpack_from("<H", d)[0]):
        crc, types, methods, n = struct.unpack_from("<IIIH", d, o)
        o += 14
        dexes.append({"key": d[o:o + n].decode(), "crc": crc, "types": types, "methods": methods,
                      "classes": [], "flags": 0, "bits": [], "hot": []})
        o += n
    assert o == len(d)

    d, o = sec.get(2, b""), 0
    while o < len(d):
        i, n = struct.unpack_from("<HH", d, o)
        last = 0
        for x in struct.unpack_from("<%dH" % n, d, o + 4):
            last += x
            dexes[i]["classes"].append(last)
        o += 4 + 2 * n

    d, o = sec.get(3, b""), 0
    while o < len(d):
        i, size, flags = struct.unpack_from("<HIH", d, o)
        end, o, x = o + 6 + size, o + 8, dexes[i]
        x["flags"] = flags
        width = x["methods"] * bin(flags & ~HOT).count("1")
        bits = int.from_bytes(d[o:o + (width + 7) // 8], "little")
        o += (width + 7) // 8
        for f in range(bin(flags & ~HOT).count("1")):
            x["bits"].append([m for m in range(x["methods"]) if bits >> (f * x["methods"] + m) & 1])
        last = 0
        while o < end:
            diff, caches = struct.unpack_from("<HH", d, o)
            o += 4
            last += diff
            x["hot"].append(last)
            # Inline caches only fine-tune the result and hold more type numbers: skipped, not kept
            for _ in range(caches):
                o += 2
                o += 1 + (2 * d[o] if d[o] < 6 else 0)  # 6 and 7: too many types, no list follows
        assert o == end, "unknown method data"
    return b[4:8], dexes, sec.get(1, b"\0\0")


def build(version, dexes, extra):
    names = struct.pack("<H", len(dexes))
    classes = methods = b""
    for i, x in enumerate(dexes):
        names += struct.pack("<IIIH", x["crc"], x["types"], x["methods"], len(x["key"])) + x["key"].encode()
        delta = lambda v: [b - a for a, b in zip([0] + v, v)]
        if x["classes"]:
            classes += struct.pack("<HH%dH" % len(x["classes"]), i, len(x["classes"]), *delta(x["classes"]))
        if x["flags"]:
            bits = 0
            for f, l in enumerate(x["bits"]):
                for m in l:
                    bits |= 1 << (f * x["methods"] + m)
            d = struct.pack("<H", x["flags"]) + bits.to_bytes((x["methods"] * len(x["bits"]) + 7) // 8, "little")
            d += b"".join(struct.pack("<HH", m, 0) for m in delta(x["hot"]))
            methods += struct.pack("<HI", i, len(d)) + d
    sections = [(0, names, 0)] + [(k, zlib.compress(s, 9), len(s))
                                  for k, s in ((1, extra), (2, classes), (3, methods)) if s != b"\0\0" and s]
    out = b"pro\0" + version + struct.pack("<I", len(sections))
    off = len(out) + 16 * len(sections)
    for k, s, n in sections:
        out += struct.pack("<4I", k, off, len(s), n)
        off += len(s)
    return out + b"".join(s for _, s, _ in sections)


def remap(dexes, old_dir, new_dir):
    for x in dexes:
        new = load(new_dir, x["key"])
        if not new or new.checksum == x["crc"]:
            continue
        old = load(old_dir, x["key"])
        assert old and old.checksum == x["crc"], f"{x['key']}: the original jar is not the one of the profile"
        t = {n: i for i, n in enumerate(new.types)}
        m = {n: i for i, n in enumerate(new.methods)}
        types = lambda l: sorted({t[old.types[i]] if i < x["types"] else i - x["types"] + len(new.types)
                                  for i in l if i >= x["types"] or old.types[i] in t})
        meths = lambda l: sorted({m[old.methods[i]] for i in l if old.methods[i] in m})
        before = len(x["hot"])
        x.update(classes=types(x["classes"]), hot=meths(x["hot"]), bits=[meths(l) for l in x["bits"]],
                 crc=new.checksum, types=len(new.types), methods=len(new.methods))
        print(f"{x['key']}: kept {len(x['hot'])} of {before} hot methods")
        assert len(x["hot"]) >= before * 0.95, "too much was lost"


if __name__ == "__main__":
    source, old_dir, new_dir, target = sys.argv[1:]
    version, dexes, extra = parse(open(source, "rb").read())
    remap(dexes, old_dir, new_dir)
    out = build(version, dexes, extra)
    assert parse(out)[1] == dexes
    open(target, "wb").write(out)
