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
