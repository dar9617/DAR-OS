for i in "dt" "dtbo" "init_boot" "vendor_boot"; do
    LOG "- Removing $i.img"

    if [[ -f "$WORK_DIR/kernel/$i.img" ]]; then
        EVAL "rm -f \"$WORK_DIR/kernel/$i.img\""
    fi
done

LOG "- Adding custom kernel image"
EVAL "cp \"$MODPATH/kernel_20261210-dream2lte.img\" \"$WORK_DIR/kernel/boot.img\""

# Samsung's GPU table no longer holds the big CPU cores back at 1.7 GHz while the GPU works
EVAL "python3 \"$MODPATH/gpu_table.py\" \"$WORK_DIR/kernel/boot.img\"" || ABORT "The kernel's GPU table does not match"
