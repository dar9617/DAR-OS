SKIPUNZIP=1

# dsu.c explains how this works
python3 "$MODPATH/panel_scaler.py" "$WORK_DIR/vendor/lib64/libexynosdisplay.so" || ABORT "The composer could not be adapted"

# Always On Display: the display HAL is built without doze support, so AOD ran the panel at full power (70 nits,
# ~110 mA in standby instead of ~45 mA). The kernel has the panel's low-power mode; let the HAL use it.
DISPLAY_HAL="$WORK_DIR/vendor/lib64/libexynosdisplay.so"
# Allow doze in ExynosPrimaryDisplay::setPowerMode
HEX_PATCH "$DISPLAY_HAL" \
    "f503012ab9d20094a87a1e121f05007161000054150180524b000014" \
    "f503012ab9d20094a87a1e121f05007103000014150180524b000014" || ABORT "Display HAL does not match"
# getDozeSupport: yes
HEX_PATCH "$DISPLAY_HAL" \
    "e0031f2a3f0000b9c0035fd600000000" \
    "28008052e0031f2a280000b9c0035fd6" || ABORT "Display HAL does not match"
# getDisplayCapabilities: add DOZE (2) for the main display only
HEX_PATCH "$DISPLAY_HAL" \
    "fd7bbfa9fd03009108105cf9290080521f0100f12505891aa20100b4240040b9bf00046bc1010054880000b46900805228008052490000b929008052e0031f2a497828b8fd7bc1a8c0035fd6e0031f2a250000b9fd7bc1a8c0035fd6c1feffd0c2fefff0c3fefff0" \
    "08105cf9091040b91f0100f1ea079f1a3f0100714a158a1a4a050011c20100b42b0040b97f010a6bc1010054680000b46b0080524b4400b82b0080524b4400b8690000354b0080524b0000b9e0031f2ac0035fd62a0000b9e0031f2ac0035fd680008052c0035fd6" || ABORT "Display HAL does not match"
