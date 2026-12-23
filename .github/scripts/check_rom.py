#!/usr/bin/env python3
"""Offline checks on a built ROM. Usage: check_rom.py <work_dir> <target_files.zip> <config.sh>
Exits 1 if an image exceeds its partition. Missing libraries are only listed:
ponytail: libs inside APEX/linker namespaces are not resolved, so that list is a hint, not proof."""
import collections, os, re, struct, subprocess, sys, zipfile

READELF = os.environ.get("READELF", "readelf")


def image_size(head, size):
    """Unpacked size of an image, reading the Android sparse header if there is one."""
    if len(head) >= 28 and struct.unpack_from("<I", head)[0] == 0xED26FF3A:
        block, blocks = struct.unpack_from("<II", head, 12)
        return block * blocks
    return size


def elf_files(root):
    for d, _, names in os.walk(root):
        for n in names:
            p = os.path.join(d, n)
            if os.path.islink(p) or not os.path.isfile(p):
                continue
            with open(p, "rb") as f:
                h = f.read(5)
            if h[:4] == b"\x7fELF":
                yield p, 64 if h[4] == 2 else 32


def needed(paths):
    out = {}
    for i in range(0, len(paths), 200):
        chunk = paths[i:i + 200]
        # /dev/null keeps the "File:" headers even for a single path
        txt = subprocess.run([READELF, "-dW", *chunk, "/dev/null"], capture_output=True, text=True, errors="replace").stdout
        cur = None
        for line in txt.splitlines():
            if line.startswith("File: "):
                cur = line[6:].strip()
            elif "(NEEDED)" in line and cur:
                out.setdefault(cur, []).append(re.search(r"\[(.+?)\]", line).group(1))
    return out


ROOTS = {"system": ["system/system"], "vendor": ["vendor"], "product": ["product", "system/system/product"],
         "system_ext": ["system_ext", "system/system/system_ext"], "odm": ["odm", "vendor/odm"]}


def services(work):
    """List init services whose program is not in the ROM (offline charging, Bluetooth, fingerprint...)."""
    missing = set()
    for d, _, names in os.walk(work):
        for n in names:
            if n.endswith(".rc") and os.path.isfile(os.path.join(d, n)):
                for name, exe in re.findall(r"^\s*service\s+(\S+)\s+(/\S+)", open(os.path.join(d, n), errors="replace").read(), re.M):
                    part, _, rest = exe[1:].partition("/")
                    if part in ROOTS and not any(os.path.lexists(os.path.join(work, r, rest)) for r in ROOTS[part]):
                        missing.add(f"- `{name}`: `{exe}` ({n})")
    print(f"\n### Service tanpa program ({len(missing)})\n")
    print("\n".join(sorted(missing)))


def props(work):
    print("\n### Setelan memori\n")
    for d, _, names in os.walk(work):
        for n in names:
            if n in ("build.prop", "default.prop"):
                f = os.path.join(d, n)
                for line in open(f, errors="replace"):
                    if re.match(r"[^#]*(dha|lmk|fha|bservice|chimera|heap|zram|ramplus|swap|low_ram|dexopt|dex2oat|nativeblur)[^=]*=", line):
                        print(f"- `{line.strip()}` ({os.path.relpath(f, work)})")


def main(work, zf, cfg):
    limits = dict(re.findall(r'^TARGET_(\w+)_PARTITION_SIZE="?(\d+)"?', open(cfg).read(), re.M))
    failed = False
    print("### Ukuran partisi\n\n| Image | Ukuran | Batas | Hasil |\n|---|---|---|---|")
    with zipfile.ZipFile(zf) as z:
        for i in z.infolist():
            name = os.path.basename(i.filename)
            limit = limits.get(name[:-4].upper()) if name.endswith(".img") else None
            if not limit:
                continue
            with z.open(i) as f:
                size = image_size(f.read(28), i.file_size)
            ok = size <= int(limit)
            failed |= not ok
            print(f"| {name} | {size/2**20:.0f} MB | {int(limit)/2**20:.0f} MB | {'OK' if ok else 'TERLALU BESAR'} |")

    elfs = dict(elf_files(work))
    have = {(os.path.basename(p), b) for p, b in elfs.items()}
    for d, _, names in os.walk(work):  # libraries that are symlinks
        have |= {(n, 64 if "lib64" in d else 32) for n in names if n.endswith(".so") and os.path.islink(os.path.join(d, n))}
    missing = collections.defaultdict(list)
    for p, libs in needed(list(elfs)).items():
        for lib in libs:
            if (lib, elfs[p]) not in have:
                missing[(lib, elfs[p])].append(os.path.relpath(p, work))
    print(f"\n### Library yang tidak ditemukan ({len(missing)} dari {len(elfs)} file ELF; bisa berada di APEX)\n")
    for (lib, bits), users in sorted(missing.items(), key=lambda x: -len(x[1])):
        print(f"- `{lib}` ({bits}-bit): {len(users)} pemakai, mis. `{users[0]}`")

    apps = []
    for d, sub, _ in os.walk(work):
        if os.path.basename(d) in ("app", "priv-app"):
            for a in sub:
                size = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(os.path.join(d, a))
                           for f in fs if not os.path.islink(os.path.join(r, f)))
                apps.append((size, os.path.relpath(os.path.join(d, a), work)))
    print(f"\n### Aplikasi bawaan ({len(apps)}, {sum(a[0] for a in apps)/2**20:.0f} MB)\n")
    for size, a in sorted(apps, reverse=True):
        print(f"- {size/2**20:.1f} MB `{a}`")
    services(work)
    props(work)
    return failed


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
