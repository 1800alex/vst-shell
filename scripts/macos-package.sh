#!/usr/bin/env bash
# Signs the plug-in bundles in a folder and packs them in a macOS installer (.pkg) that puts them into the user's own
# ~/Library/Audio/Plug-Ins: no password, and the same place INSTALL.txt names. A plug-in's release.sh calls it.
#
#   scripts/macos-package.sh <folder with the .vst3 / .component and the license texts> "ST Sat" 0.3.7 <out.pkg>
#
# With Developer ID certificates in the keychain, everything is signed, notarised by Apple and stapled, the bundles in the
# folder too (so a zip made from it afterwards opens without a warning as well). Without them the bundles are signed ad hoc
# and the .pkg not at all: good for a test on this Mac, not for users. To see which one it was:
#   xcrun stapler validate <out.pkg>
#
# Settings (normally none is needed):
#   ST_SIGN_APP, ST_SIGN_INSTALLER   the certificates' names or hashes, when the keychain has several
#   ST_NOTARY_PROFILE                the login saved with "xcrun notarytool store-credentials" (default: st-notary)
#   ST_SIGN=0                        do not sign, even if the certificates are there
set -euo pipefail

[[ $# -eq 4 && -d "$1" ]] || { echo "usage: $0 <folder> <product> <version> <out.pkg>" >&2; exit 1; }
STAGE="$(cd "$1" && pwd)"; PRODUCT="$2"; VERSION="$3"; PKG="$4"
MIN_MACOS="11.0"
PROFILE="${ST_NOTARY_PROFILE:-st-notary}"
VST3="$STAGE/$PRODUCT.vst3"
AU="$STAGE/$PRODUCT.component"
for needed in "$VST3" "$AU" "$STAGE/LICENSE.txt" "$STAGE/THIRD-PARTY-LICENSES.txt"; do
    [[ -e "$needed" ]] || { echo "missing: $needed" >&2; exit 1; }
done

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

identity() { # "Developer ID Application" -> the hash of the one valid certificate of that kind, or nothing
    local found
    found="$(security find-identity -v | awk -v kind="\"$1: " 'index($0, kind) { print $2 }' | sort -u)"
    [[ "$(grep -c . <<< "$found")" -le 1 ]] || { echo "several \"$1\" certificates: choose one with ST_SIGN_APP / ST_SIGN_INSTALLER" >&2; return 1; }
    echo "$found"
}

APP="" INSTALLER=""
if [[ "${ST_SIGN:-1}" != 0 ]]; then
    APP="${ST_SIGN_APP:-}";             [[ -n "$APP" ]]       || APP="$(identity "Developer ID Application")"
    INSTALLER="${ST_SIGN_INSTALLER:-}"; [[ -n "$INSTALLER" ]] || INSTALLER="$(identity "Developer ID Installer")"
fi
if [[ -n "$APP" || -n "$INSTALLER" ]]; then
    # half a setup must not quietly give an unsigned release
    [[ -n "$APP" ]]       || { echo "no \"Developer ID Application\" certificate in the keychain" >&2; exit 1; }
    [[ -n "$INSTALLER" ]] || { echo "no \"Developer ID Installer\" certificate in the keychain" >&2; exit 1; }
    xcrun notarytool history --keychain-profile "$PROFILE" > /dev/null \
        || { echo "Apple's notary service can't be reached with the saved login \"$PROFILE\" (docs/RELEASING.md)" >&2; exit 1; }
    SIGN=(--sign "$APP" --options runtime --timestamp)
    echo "==> Signing with Developer ID"
else
    SIGN=(--sign -)
    echo "==> Signing ad hoc: no Developer ID certificates"
fi

# A helper program is its own process, so the hardened runtime applies to it and not the DAW's settings. ST Split's loads
# other companies' plug-ins, which only works with these. (A plug-in's own binary gets none: it runs under the DAW's.)
cat > "$WORK/helper.entitlements" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
    <key>com.apple.security.cs.disable-library-validation</key><true/>
    <key>com.apple.security.cs.allow-jit</key><true/>
    <key>com.apple.security.cs.allow-unsigned-executable-memory</key><true/>
</dict></plist>
XML

for bundle in "$VST3" "$AU"; do
    # the installer shows no license page, so the texts travel inside the plug-ins
    mkdir -p "$bundle/Contents/Resources"
    cp "$STAGE/LICENSE.txt" "$STAGE/THIRD-PARTY-LICENSES.txt" "$bundle/Contents/Resources/"
    xattr -cr "$bundle"
    # from the inside out: the bundle's signature seals the helpers'
    if [[ -d "$bundle/Contents/Helpers" ]]; then
        while IFS= read -r -d '' helper; do
            codesign --force "${SIGN[@]}" --entitlements "$WORK/helper.entitlements" "$helper"
        done < <(find "$bundle/Contents/Helpers" -type f -perm +111 -print0)
    fi
    codesign --force "${SIGN[@]}" "$bundle"
    codesign --verify --deep --strict "$bundle"
done

echo "==> Building the installer"
ID="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$VST3/Contents/Info.plist")"
component() { # bundle, folder below Plug-Ins, name -> $WORK/<name>.pkg
    local root="$WORK/root-$3"
    mkdir -p "$root"
    ditto "$1" "$root/$(basename "$1")"
    pkgbuild --quiet --analyze --root "$root" "$WORK/$3.plist"
    # Not relocatable: the installer would otherwise look for another copy with this bundle id (a build folder!) and
    # replace that one. Not version-checked: installing an older version again must work.
    plutil -replace 0.BundleIsRelocatable -bool NO "$WORK/$3.plist"
    plutil -replace 0.BundleIsVersionChecked -bool NO "$WORK/$3.plist"
    pkgbuild --quiet --root "$root" --component-plist "$WORK/$3.plist" --identifier "$ID.$3.pkg" --version "$VERSION" \
             --install-location "/Library/Audio/Plug-Ins/$2" "$WORK/$3.pkg"
}
component "$VST3" VST3 vst3
component "$AU" Components au

mkdir -p "$WORK/text"
cat > "$WORK/text/welcome.txt" <<TXT
This installs $PRODUCT $VERSION for your user account, as VST3 and Audio Unit. An older version is replaced; your presets and sessions stay.

Please quit your DAW first.

If you once copied $PRODUCT to the Library folder of the whole Mac (/Library/Audio/Plug-Ins), delete it there, or your DAW may keep loading that older copy.
TXT
cat > "$WORK/text/conclusion.txt" <<TXT
$PRODUCT $VERSION is installed. Start your DAW: it finds the plug-in when it scans.

To remove it, delete "$PRODUCT" from the folders VST3 and Components in Library/Audio/Plug-Ins in your home folder.
TXT
cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$PRODUCT $VERSION</title>
    <welcome file="welcome.txt" mime-type="text/plain"/>
    <conclusion file="conclusion.txt" mime-type="text/plain"/>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <volume-check><allowed-os-versions><os-version min="$MIN_MACOS"/></allowed-os-versions></volume-check>
    <choices-outline><line choice="all"/></choices-outline>
    <choice id="all" title="$PRODUCT"><pkg-ref id="$ID.vst3.pkg"/><pkg-ref id="$ID.au.pkg"/></choice>
    <pkg-ref id="$ID.vst3.pkg" version="$VERSION">vst3.pkg</pkg-ref>
    <pkg-ref id="$ID.au.pkg" version="$VERSION">au.pkg</pkg-ref>
</installer-gui-script>
XML
rm -f "$PKG"
productbuild --quiet --distribution "$WORK/distribution.xml" --package-path "$WORK" --resources "$WORK/text" \
             ${INSTALLER:+--sign "$INSTALLER" --timestamp} "$PKG"

if [[ -z "$INSTALLER" ]]; then
    echo "==> $PKG is NOT signed: for tests on this Mac only"
    exit 0
fi

echo "==> Apple checks it (notarisation)"
xcrun notarytool submit "$PKG" --keychain-profile "$PROFILE" --wait --output-format json > "$WORK/notary.json" || true
if [[ "$(plutil -extract status raw -o - "$WORK/notary.json" 2> /dev/null)" != "Accepted" ]]; then
    cat "$WORK/notary.json" >&2
    id="$(plutil -extract id raw -o - "$WORK/notary.json" 2> /dev/null)" \
        && xcrun notarytool log "$id" --keychain-profile "$PROFILE" >&2
    rm -f "$PKG"
    echo "Apple did not accept $PRODUCT $VERSION" >&2
    exit 1
fi
# the answer covers what is inside the installer too, so the bundles get their ticket from the same submission
for item in "$PKG" "$VST3" "$AU"; do xcrun stapler staple -q "$item"; done
spctl --assess --type install "$PKG"
echo "==> $PKG is signed and notarised"
