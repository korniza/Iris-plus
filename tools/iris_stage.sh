#!/usr/bin/env bash
# What Iris-plus ships, from tools/package_app.sh's staging directory (HF and FM
# together): STAGE/data2g becomes STAGE/Iris-plus with the FM programs alone,
# the station profiles and the quick start.
#   tools/iris_stage.sh [staging-dir]
set -euo pipefail
STAGE="${1:-dist}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
app="$STAGE/Iris-plus"
mv "$STAGE/data2g" "$app"
mv "$app/data2g-portable" "$app/iris-plus-portable"
mkdir "$app/profiles"
cp "$ROOT"/profiles/*.conf "$app/profiles/"
cp "$ROOT/docs/fm-quickstart-el.md" "$ROOT/LICENSE" "$ROOT/LICENSE_exception" "$ROOT/LICENSE_ion" "$app/"
if [ -f "$app/iris-plus.exe" ]; then
    rm "$app"/data2g-*.exe
    cp "$ROOT"/profiles/*.bat "$app/"
    exit 0
fi
# Linux: the programs are in bin/, behind launchers that point at the bundled Qt.
rm "$app"/bin/data2g-* "$app/data2g"
desktop="$app/share/applications"
rm "$desktop/org.cleverdomain.data2g.desktop"
rm -r "$app/share/metainfo"  # upstream's store entry
icons="$app/share/icons/hicolor"
rm "$icons"/*/apps/org.cleverdomain.data2g.*
for png in "$ROOT"/native/packaging/icons/iris-plus-*.png; do
    size="${png##*-}"; size="${size%.png}"
    cp "$png" "$icons/${size}x${size}/apps/io.github.korniza.irisplus.png"
done
cp "$ROOT/native/packaging/iris-plus.svg" "$icons/scalable/apps/io.github.korniza.irisplus.svg"
sed -i 's/^Icon=.*/Icon=io.github.korniza.irisplus/' "$desktop/io.github.korniza.irisplus.desktop"
for prog in iris-plus iris-plus-host iris-plus-web; do
    cat > "$app/$prog" <<LAUNCH
#!/bin/sh
here="\$(cd "\$(dirname "\$(readlink -f "\$0")")" && pwd)"
export LD_LIBRARY_PATH="\$here/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="\$here/plugins\${QT_PLUGIN_PATH:+:\$QT_PLUGIN_PATH}"
exec "\$here/bin/$prog" "\$@"
LAUNCH
    chmod +x "$app/$prog"
done
