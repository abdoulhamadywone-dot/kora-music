#!/usr/bin/env bash
# Builds an installable macOS .pkg (VST3 + AU + standalone app)
# usage: installer/macos/build_pkg.sh <version> <artefacts dir> <output dir>
set -euo pipefail
VERSION="$1"
ART="$2"
OUT="$3"
NAME="Potal"
ID="com.diagnosticmusic.compresseur"
WORK="$(mktemp -d)"
mkdir -p "$OUT" "$WORK/scripts"
# version 1 had another file name: remove it, or both would answer to the same identifier
cat > "$WORK/scripts/preinstall" <<'EOS'
#!/bin/bash
rm -rf "/Library/Audio/Plug-Ins/VST3/Diagnostic Musique Compresseur.vst3" \
       "/Library/Audio/Plug-Ins/Components/Diagnostic Musique Compresseur.component" \
       "/Applications/Diagnostic Musique Compresseur.app"
exit 0
EOS
chmod +x "$WORK/scripts/preinstall"

stage() { # $1 = component id, $2 = source bundle, $3 = install location
    local root="$WORK/$1/root"
    mkdir -p "$root"
    cp -R "$2" "$root/"
    # ad-hoc signature: required for Apple Silicon to load the binary
    codesign --force --deep --sign - "$root/$(basename "$2")"
    pkgbuild --root "$root" --scripts "$WORK/scripts" --identifier "$ID.$1" --version "$VERSION" \
             --install-location "$3" "$WORK/$1.pkg"
}

stage vst3 "$ART/VST3/$NAME.vst3" "/Library/Audio/Plug-Ins/VST3"
stage au   "$ART/AU/$NAME.component" "/Library/Audio/Plug-Ins/Components"
stage app  "$ART/Standalone/$NAME.app" "/Applications"

cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$NAME $VERSION</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <choices-outline>
        <line choice="vst3"/>
        <line choice="au"/>
        <line choice="app"/>
    </choices-outline>
    <choice id="vst3" title="Plugin VST3" description="Pour Cubase, Studio One, Ableton Live, Reaper...">
        <pkg-ref id="$ID.vst3"/>
    </choice>
    <choice id="au" title="Plugin Audio Unit" description="Pour Logic Pro et GarageBand">
        <pkg-ref id="$ID.au"/>
    </choice>
    <choice id="app" title="Application autonome" description="Potal sans DAW">
        <pkg-ref id="$ID.app"/>
    </choice>
    <pkg-ref id="$ID.vst3" version="$VERSION">vst3.pkg</pkg-ref>
    <pkg-ref id="$ID.au" version="$VERSION">au.pkg</pkg-ref>
    <pkg-ref id="$ID.app" version="$VERSION">app.pkg</pkg-ref>
</installer-gui-script>
EOF

productbuild --distribution "$WORK/distribution.xml" --package-path "$WORK" \
             "$OUT/Diagnostic-Musique-Compresseur-$VERSION-macOS.pkg"
echo "Built $OUT/Diagnostic-Musique-Compresseur-$VERSION-macOS.pkg"
