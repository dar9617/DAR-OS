SKIPUNZIP=1

# dsu.c explains how this works
python3 "$MODPATH/panel_scaler.py" "$WORK_DIR/vendor/lib64/libexynosdisplay.so" || ABORT "The composer could not be adapted"
