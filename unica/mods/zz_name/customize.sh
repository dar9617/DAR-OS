# Done here and not in the string files, to keep merges from upstream clean.
# The last disclaimer paragraph sends people to the UN1CA channels for help, so it is dropped.
for f in "SecSettings/SecSettings.apk" "SecSetupWizard_Global/SecSetupWizard_Global.apk"; do
    LOG "- Renaming UN1CA to DAR OS in /system/system/priv-app/$f"
    if ! grep -r -q "UN1CA" "$APKTOOL_DIR/system/priv-app/$f/res/values/strings.xml"; then
        ABORT "UN1CA texts not found in $f"
    fi
    find "$APKTOOL_DIR/system/priv-app/$f/res" -path "*/values*/strings.xml" -exec sed -i -E \
        -e '/disclaimer_unica_description/s/\\n\\n([^\\]|\\[^n])*Telegram[^<"]*("?<\/string>)/\2/' \
        -e "s/UN1CA/DAR OS/g" {} +
done

# Pictures drawn from the same letters as the boot animation (tools/bootanim)
APP="$APKTOOL_DIR/system/priv-app"
EVAL "rm \"$APP/SecSettings/SecSettings.apk/res/drawable-nodpi/unica_logo.webp\""
EVAL "cp \"$MODPATH/unica_logo.png\" \"$APP/SecSettings/SecSettings.apk/res/drawable-nodpi/unica_logo.png\""
EVAL "cp \"$MODPATH/sec_ic_settings_unica.xml\" \"$APP/SecSettings/SecSettings.apk/res/drawable/sec_ic_settings_unica.xml\""
EVAL "rm \"$APP/SecSetupWizard_Global/SecSetupWizard_Global.apk/res/drawable-xxhdpi/suw_ic_unica.webp\""
EVAL "cp \"$MODPATH/suw_ic_unica.png\" \"$APP/SecSetupWizard_Global/SecSetupWizard_Global.apk/res/drawable-xxhdpi/suw_ic_unica.png\""
unset APP

# Settings > About phone > Software information > Build number
SET_PROP "system" "ro.build.display.id" "DAR OS $ROM_VERSION"
