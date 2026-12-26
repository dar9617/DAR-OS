SKIPUNZIP=1

# src/daros_iris.c explains how this works, src/build.sh makes the files. The iris trustlet and the old camera driver
# with the iris camera are part of the phone's own vendor files.
# Git changes line ends in files it does not know as binary, so the program is called .bin until it is in the ROM.
EVAL "cp \"$MODPATH/vendor/bin/hw/daros_iris.bin\" \"$WORK_DIR/vendor/bin/hw/daros_iris\""
SET_METADATA "vendor" "bin/hw/daros_iris" 0 2000 755 "u:object_r:daros_iris_exec:s0"
ADD_TO_WORK_DIR "$MODPATH" "vendor" "etc/init/daros_iris.rc" 0 0 644 "u:object_r:vendor_configs_file:s0"
EVAL "cat \"$MODPATH/src/daros_iris.cil\" >> \"$WORK_DIR/vendor/etc/selinux/vendor_sepolicy.cil\""

# The iris camera and the other cameras hang the kernel driver when both are open. src/camera.c goes in front of the
# camera wrapper and lets only one of them in.
EVAL "mv \"$WORK_DIR/vendor/lib/hw/camera.universal8895.so\" \"$WORK_DIR/vendor/lib/hw/camera.asli.universal8895.so\""
SET_METADATA "vendor" "lib/hw/camera.asli.universal8895.so" 0 0 644 "u:object_r:vendor_file:s0"
ADD_TO_WORK_DIR "$MODPATH" "vendor" "lib/hw/camera.universal8895.so" 0 0 644 "u:object_r:vendor_file:s0"

# The app runs as the system user, so it has to carry the platform key of the ROM. The file here has the AOSP one.
ADD_TO_WORK_DIR "$MODPATH" "system" "system/app/DarosIris.apk" 0 0 644 "u:object_r:system_file:s0"
if $ROM_IS_OFFICIAL; then
    EVAL "signapk \"$SRC_DIR/security/unica_platform.x509.pem\" \"$SRC_DIR/security/unica_platform.pk8\" \"$MODPATH/system/system/app/DarosIris.apk\" \"$WORK_DIR/system/system/app/DarosIris.apk\""
fi
