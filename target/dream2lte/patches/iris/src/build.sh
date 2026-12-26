#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the three files this module ships. Only needed after a change in this folder.
# Usage: build.sh <libMcClient.so, from /vendor/lib of the phone>      (Android SDK 36, NDK 27, JDK 17 or newer)
set -e
LIB="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
JAR="$SDK/platforms/android-36/android.jar"
BT="$(ls -d "$SDK"/build-tools/36.* | tail -1)"
CC="$(ls -d "$SDK"/ndk/27.*/toolchains/llvm/prebuilt/*/bin | tail -1)/armv7a-linux-androideabi35-clang -O2 -Wall -Wextra -Wno-unused-parameter -s"
KEY="../../../../../security/aosp_platform"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir -p ../vendor/bin/hw ../vendor/lib/hw ../system/system/app "$TMP"/{stubs,classes,dex}

$CC -o ../vendor/bin/hw/daros_iris.bin daros_iris.c "$LIB" -llog -Wl,--allow-shlib-undefined
$CC -shared -fPIC -fvisibility=hidden -Wl,-soname,camera.universal8895.so -o ../vendor/lib/hw/camera.universal8895.so camera.c -ldl

"$BT/aapt2" compile --dir app/res -o "$TMP/res.zip"
"$BT/aapt2" link -o "$TMP/a.apk" -I "$JAR" --manifest app/AndroidManifest.xml --java "$TMP/gen" "$TMP/res.zip"
javac -nowarn -source 17 -target 17 -cp "$JAR" -d "$TMP/stubs" $(find app/stubs -name '*.java')
javac -nowarn -source 17 -target 17 -cp "$TMP/stubs:$JAR" -d "$TMP/classes" $(find app/src "$TMP/gen" -name '*.java')
"$BT/d8" --release --lib "$JAR" --classpath "$TMP/stubs" --min-api 36 --output "$TMP/dex" $(find "$TMP/classes" -name '*.class')
(cd "$TMP/dex" && TZ=UTC touch -t 200901010000 classes.dex && TZ=UTC zip -q -0 -X ../a.apk classes.dex)
"$BT/zipalign" -f 4 "$TMP/a.apk" "$TMP/b.apk"
"$BT/apksigner" sign --key "$KEY.pk8" --cert "$KEY.x509.pem" --out ../system/system/app/DarosIris.apk "$TMP/b.apk"
rm -f ../system/system/app/DarosIris.apk.idsig
