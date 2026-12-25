#!/bin/bash
# Makes an unsigned macOS installer from a finished build: package_mac.sh <build dir> <output.pkg>
set -euo pipefail
artefacts="$1/Ratio910_artefacts/Release"
output="$2"
version=0.1.0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

root="$work/root"
mkdir -p "$root/Library/Audio/Plug-Ins/Components" "$root/Library/Audio/Plug-Ins/VST3" "$root/Applications"
ditto "$artefacts/AU/Ratio 910.component" "$root/Library/Audio/Plug-Ins/Components/Ratio 910.component"
ditto "$artefacts/VST3/Ratio 910.vst3" "$root/Library/Audio/Plug-Ins/VST3/Ratio 910.vst3"
ditto "$artefacts/Standalone/Ratio 910.app" "$root/Applications/Ratio 910.app"

# Ad-hoc signatures: Apple silicon refuses to load code with none.
for bundle in "$root"/Library/Audio/Plug-Ins/*/* "$root"/Applications/*; do
    codesign --force --deep --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done

# Without this, Installer may "update" a copy of the bundle found elsewhere on the disk.
pkgbuild --analyze --root "$root" "$work/components.plist"
count=$(grep -c RootRelativeBundlePath "$work/components.plist")
for ((i = 0; i < count; i++)); do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$work/components.plist"
done

pkgbuild --root "$root" --component-plist "$work/components.plist" \
    --identifier com.ratio910.installer --version "$version" --install-location / "$output"
