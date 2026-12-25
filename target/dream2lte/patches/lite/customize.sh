SKIPUNZIP=1

ADD_TO_WORK_DIR "$MODPATH" "vendor" "etc/permissions/dream2lte_sensors.xml" 0 0 644 "u:object_r:vendor_configs_file:s0"

# "enforce" keeps the phone from booting when one system app lacks one line in a permission list
for p in "system" "system_ext" "product" "vendor"; do
    if [ "$(GET_PROP "$p" "ro.control_privapp_permissions")" ]; then
        SET_PROP "$p" "ro.control_privapp_permissions" "log"
    fi
done

# Heart rate in Samsung Health: raw light values (sensors.bio.so) -> sensors.hrm.so + libhr.so -> HealthService -> Samsung Health
# libhr.so and HealthService are the stock phone's own files (G955FXXUCDVG4), from a public dump of that firmware.
STOCK="https://raw.githubusercontent.com/leddaz-dump-stash/samsung_dream2lte_dump/0af785506bb9f2126746b561dd583d36e2766144/system"

# STOCK_FILE <path in the dump> <partition> <path in the partition> <label> <sha256>
STOCK_FILE()
{
    local FILE="$WORK_DIR/$2/$3"
    for i in 1 2 3 4 5; do
        DOWNLOAD_FILE "$STOCK/$1" "$FILE" && echo "$5  $FILE" | sha256sum -c --status && break
        [ "$i" = 5 ] && ABORT "Could not download the stock file $1"
        sleep 20
    done
    SET_METADATA "$2" "$3" 0 0 644 "$4"
}

STOCK_FILE "lib64/libhr.so" "vendor" "lib64/libhr.so" "u:object_r:vendor_file:s0" \
    "d1cc6031a1dae1dcc61bbb8231610ca026089c0f4daf9e6dd901d894f688caaf"
# It lists two system libraries that it does not use and that vendor code cannot load.
python3 - "$WORK_DIR/vendor/lib64/libhr.so" <<'PY' || ABORT "libhr.so could not be adapted"
import sys
f = sys.argv[1]
b = open(f, "rb").read()
for old, new in ((b"\0libandroid.so\0", b"\0liblog.so\0"), (b"\0libstdc++.so\0", b"\0libc.so\0")):
    assert b.count(old) == 1, old
    b = b.replace(old, new.ljust(len(old), b"\0"))
open(f, "wb").write(b)
PY
ADD_TO_WORK_DIR "$MODPATH" "vendor" "lib64/sensors.hrm.so" 0 0 644 "u:object_r:vendor_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "vendor" "etc/sensors/hals.conf" 0 0 644 "u:object_r:vendor_configs_file:s0"

SET_METADATA "system" "system/priv-app/HealthService" 0 0 755 "u:object_r:system_file:s0"
STOCK_FILE "priv-app/HealthService/HealthService.apk" "system" "system/priv-app/HealthService/HealthService.apk" \
    "u:object_r:system_file:s0" "ad9b51009d181b56b68f16db9e33a0d2b21eecf9f50065402832b3a26cc28832"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/etc/permissions/privapp-permissions-com.sec.android.service.health.xml" 0 0 644 "u:object_r:system_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/etc/init/daros_health.rc" 0 0 644 "u:object_r:system_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/bin/daros_health.sh" 0 2000 755 "u:object_r:system_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/etc/init/daros_speed.rc" 0 0 644 "u:object_r:system_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "system" "system/bin/daros_speed.sh" 0 2000 755 "u:object_r:system_file:s0"

# The gallery's face search never worked here: its model files are not in this phone's vendor. It still kept 213 MB of memory
# after every photo.
DELETE_FROM_WORK_DIR "system" "system/priv-app/FaceService"

# GPS: the phone's GPS program asks Android to download where the satellites will be in the next days. The S22 firmware has
# no address for that, so every start had to listen to the sky first. These are the addresses of the stock phone.
cat >> "$WORK_DIR/system/system/etc/gps_debug.conf" <<'CONF'

LONGTERM_PSDS_SERVER_1=https://gllto1.glpals.com/4day/v5/latest/lto2.dat
LONGTERM_PSDS_SERVER_2=https://gllto2.glpals.com/4day/v5/latest/lto2.dat
CONF

unset STOCK
unset -f STOCK_FILE
