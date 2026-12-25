#!/usr/bin/env python3
"""Offline checks on a built ROM. Usage: check_rom.py <work_dir> <target_files.zip> <config.sh>
Exits 1 if an image exceeds its partition. Missing libraries are only listed:
ponytail: libs inside APEX/linker namespaces are not resolved, so that list is a hint, not proof."""
import collections, glob, os, re, struct, subprocess, sys, zipfile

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


# The files each function cannot work without. Present does not mean that it works: only the phone shows that.
HARDWARE = {
    "Wi-Fi": ["vendor/bin/hw/wpa_supplicant", "vendor/bin/hw/android.hardware.wifi@1.0-service", "vendor/bin/hw/macloader",
              "vendor/firmware/bcmdhd_sta.bin_b0", "vendor/firmware/nvram.txt_*_b0"],
    "Hotspot": ["vendor/bin/hw/hostapd"],
    "Seluler": ["vendor/bin/cbd", "vendor/bin/hw/rild", "vendor/lib64/libsec-ril.so", "vendor/bin/secril_config_svc",
                "vendor/etc/vintf/manifest/vendor.samsung.hardware.radio_manifest_2_33.xml"],
    "VoLTE dan VoWiFi": ["system/system/priv-app/imsservice", "system/system/priv-app/EpdgService"],
    "Smart View": ["system/system/bin/remotedisplay", "system/system/lib/libremotedisplay_wfd.so",
                   "system/system/lib/libremotedisplayservice.so", "system/system/lib/libtsmux.so",
                   "vendor/etc/permissions/android.hardware.wifi.direct.xml"],
    "Bluetooth": ["vendor/bin/hw/android.hardware.bluetooth@1.0-service", "vendor/firmware/bcm4361B0_*.hcd"],
    "Layar dan DeX": ["vendor/lib64/hw/hwcomposer.exynos8895.so", "vendor/lib64/hw/gralloc.exynos8895.so", "vendor/lib64/egl/libGLES_mali.so"],
    "Audio": ["vendor/bin/hw/android.hardware.audio.service", "vendor/lib/hw/audio.primary.universal8895.so"],
    "Kamera": ["vendor/bin/hw/vendor.samsung.hardware.camera.provider@4.0-service", "vendor/lib/hw/camera.universal8895.so"],
    "Aplikasi kamera": ["system/system/priv-app/SamsungCamera/SamsungCamera.apk", "system/system/cameradata/camera-feature.xml"],
    "AR Emoji": ["system/system/priv-app/AREmoji/AREmoji.apk", "system/system/cameradata/aremoji-feature.xml"],
    "Sidik jari": ["vendor/bin/hw/vendor.samsung.hardware.biometrics.fingerprint@3.0-service"],
    "Iris": ["vendor/bin/hw/*iris*"],
    "Baterai dan charger": ["vendor/bin/hw/vendor.samsung.hardware.health-service"],
    "NFC": ["vendor/bin/hw/sec.android.hardware.nfc@1.2-service", "vendor/lib64/nfc_nci_sec.so", "vendor/firmware/nfc/sec_s3nrn82_firmware.bin",
            "system/system/lib64/libnfc_sec_jni.so", "system/system/priv-app/NfcNci/NfcNci.apk"],
    "Dolby Atmos": ["vendor/lib/soundfx/libswdap.so", "vendor/etc/dolby/dax-default.xml", "system/system/priv-app/SoundAlive*/*.apk"],
    "Always On Display": ["system/system/priv-app/AODService*/*.apk"],
    "Edge": ["system/system/system_ext/priv-app/SystemUI/SystemUI.apk", "system/system/priv-app/TaskEdgePanel*/*.apk"],
    "Samsung DeX": ["system/system/priv-app/KnoxDesktopLauncher/*.apk", "system/system/priv-app/DesktopModeUiService/*.apk",
                    "system/system/etc/permissions/*desktopmode*.xml"],
    "Secure Folder": ["system/system/priv-app/SecureFolder/SecureFolder.apk", "system/system/priv-app/KnoxCore/KnoxCore.apk",
                      "system/system/etc/permissions/privapp-permissions-com.samsung.knox.securefolder.xml"],
    "GPS": ["vendor/bin/hw/gpsd", "vendor/bin/hw/vendor.samsung.hardware.gnss@2.0-service"],
    "Detak jantung": ["vendor/lib64/sensors.bio.so", "vendor/lib64/sensors.hrm.so", "vendor/lib64/libhr.so",
                      "system/system/priv-app/HealthService/HealthService.apk"],
    "Sensor dan getar": ["vendor/bin/hw/android.hardware.sensors@1.0-service", "vendor/bin/hw/vendor.samsung.hardware.vibrator-service"],
}


def hardware(work):
    print("\n### Kelengkapan perangkat keras\n\n| Fungsi | Hasil |\n|---|---|")
    for name, files in HARDWARE.items():
        gone = [f for f in files if not glob.glob(os.path.join(work, f))]
        print(f"| {name} | {'lengkap' if not gone else 'KURANG: ' + ', '.join(f'`{f}`' for f in gone)} |")


def props(work):
    print("\n### Setelan memori\n")
    for d, _, names in os.walk(work):
        for n in names:
            if n in ("build.prop", "default.prop"):
                f = os.path.join(d, n)
                for line in open(f, errors="replace"):
                    if re.match(r"[^#]*(dha|lmk|fha|bservice|chimera|heap|zram|ramplus|swap|low_ram|dexopt|dex2oat|nativeblur)[^=]*=", line):
                        print(f"- `{line.strip()}` ({os.path.relpath(f, work)})")


# What a stock Galaxy S8+ (G955FXXUCDVG4) declares. Apps hide functions whose feature is missing.
FEATURES = """bluetooth bluetooth_le camera camera.autofocus camera.flash camera.front fingerprint location.gps nfc nfc.hce nfc.hcef
opengles.aep sensor.accelerometer sensor.barometer sensor.compass sensor.gyroscope sensor.heartrate sensor.hifi_sensors sensor.light
sensor.proximity sensor.stepcounter sensor.stepdetector telephony telephony.gsm touchscreen.multitouch.jazzhand usb.accessory usb.host
wifi wifi.direct""".split()


def features(work):
    have = set()
    for f in glob.glob(os.path.join(work, "**/etc/permissions/*.xml"), recursive=True):
        have |= set(re.findall(r'<feature name="android\.hardware\.([^"]+)"', open(f, errors="replace").read()))
    gone = [f for f in FEATURES if f not in have]
    print(f"\n### Fitur bawaan S8+ yang tidak dideklarasikan\n\n{', '.join(gone) or 'tidak ada'}")


def switches(work):
    print("\n### Sakelar fitur\n")
    for line in open(os.path.join(work, "system/system/etc/floating_feature.xml"), errors="replace"):
        if re.search(r"DOLBY|SOUNDALIVE|AOD|EDGE|DEX|DESKTOP|NFC|COCKTAIL|AVATAR|IRIS|BIOAUTH|VENDOR_LIB_INFO|CAMID|BRIEF_NOTIFICATION|LED_INDICATOR|BATTERY_SUPPORT|MDNIE|SMART_MIRRORING", line):
            print(f"- `{line.strip()}`")


def heart_rate(work):
    """sensors.hrm.so assumes that the system does not calculate the heart rate and that it defines these permissions."""
    print("\n### Detak jantung di sistem\n")
    for lib in sorted(glob.glob(os.path.join(work, "system/system/lib*/libsensorservice.so"))):
        words = sorted({w.decode() for w in re.findall(rb"[ -~]{4,}", open(lib, "rb").read()) if re.search(rb"(?i)libhr|hrm|heart", w)})
        print(f"- `{os.path.relpath(lib, work)}`: {', '.join(words[:20]) or 'tidak menghitung sendiri'}")
    with zipfile.ZipFile(os.path.join(work, "system/system/framework/framework-res.apk")) as z:
        text = z.read("AndroidManifest.xml").replace(b"\0", b"")
    print("- izin:", ", ".join(sorted({p.decode() for p in re.findall(rb"com\.samsung\.permission\.(?:SSENSOR|HRM)[A-Z_]*", text)})) or "TIDAK ADA")


def boot_blockers(work):
    """With "enforce" one missing line in a permission list keeps the phone from booting.
    So does a 32-bit library in lib64: a 32-bit hwcomposer there made the S8+ restart over and over."""
    bad = [os.path.relpath(f, work) for f in glob.glob(os.path.join(work, "**/build.prop"), recursive=True)
           if re.search(r"^ro\.control_privapp_permissions=enforce", open(f, errors="replace").read(), re.M)]
    bad += [os.path.relpath(p, work) + f" ({bits}-bit)" for part in ("vendor", "system/system") for d, want in (("lib", 32), ("lib64", 64))
            for p, bits in elf_files(os.path.join(work, part, d)) if bits != want]
    print(f"\n### Penghalang booting\n\n{', '.join(bad) or 'tidak ada'}")
    return bool(bad)


def nfc(work):
    print("\n### Pengaturan NFC\n")
    for f in sorted(glob.glob(os.path.join(work, "system/system/etc/libnfc*.conf"))):
        for line in open(f, errors="replace"):
            if line.strip() and not line.startswith("#"):
                print(f"- `{line.strip()}` ({os.path.basename(f)})")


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
    hardware(work)
    services(work)
    features(work)
    switches(work)
    props(work)
    nfc(work)
    heart_rate(work)
    return boot_blockers(work) or failed


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
