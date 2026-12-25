SKIPUNZIP=1

# src/libsecfr_engine.c explains how this works. The stock phone's face engine (G955FXXUCDVG4) comes from a public dump of that firmware.
ENGINE="$WORK_DIR/vendor/lib64/libsecfr_engs8p.so"
for i in 1 2 3 4 5; do
    DOWNLOAD_FILE "https://raw.githubusercontent.com/leddaz-dump-stash/samsung_dream2lte_dump/0af785506bb9f2126746b561dd583d36e2766144/system/lib64/libsecfr_engine.so" "$ENGINE" && \
        echo "f494f0a94f4b480aa2a3d4100b6fa58b1f983c6468267804ca9ffb22b9cf188e  $ENGINE" | sha256sum -c --status && break
    [ "$i" = 5 ] && ABORT "Could not download the stock face engine"
    sleep 20
done
SET_METADATA "vendor" "lib64/libsecfr_engs8p.so" 0 0 644 "u:object_r:vendor_file:s0"

EVAL "mv \"$WORK_DIR/vendor/lib64/libsecfr_engine.so\" \"$WORK_DIR/vendor/lib64/libsecfr_engnew.so\""
SET_METADATA "vendor" "lib64/libsecfr_engnew.so" 0 0 644 "u:object_r:vendor_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "vendor" "lib64/libsecfr_engine.so" 0 0 644 "u:object_r:vendor_file:s0"
python3 "$MODPATH/src/patch.py" "$WORK_DIR/vendor/lib64" || ABORT "The face service could not be adapted"

# Never during start-up: daros_face starts the service once the phone is up, and leaves it off after three starts that went wrong
RC="$WORK_DIR/vendor/etc/init/face-default-sec.rc"
EVAL "sed -i \"s/^    class hal\$/    class hal\n    disabled/\" \"$RC\""
[ "$(grep -c "^    disabled$" "$RC")" = "1" ] || ABORT "The face service would start by itself"
cat >> "$RC" <<'EOF'


on property:debug.daros.face=1
    start sec-biometrics-face-aidl

on property:debug.daros.face=0
    stop sec-biometrics-face-aidl
EOF
ADD_TO_WORK_DIR "$MODPATH" "system" "system/etc/init/daros_face.rc" 0 0 644 "u:object_r:system_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/bin/daros_face.sh" 0 2000 755 "u:object_r:system_file:s0"

unset ENGINE RC
