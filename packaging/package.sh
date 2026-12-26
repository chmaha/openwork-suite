#!/bin/sh
set -eu
system=$1 build=$2 out=$3
version=$(sed -n 's/^project(.*VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
name="Openwork-Suite-$version-$system"
work="$build/package/$name"
rm -rf "$build/package"
mkdir -p "$work/VST3" "$work/CLAP" "$work/licences" "$out"
count=0
for p in "$build"/Openwork*_artefacts/Release/VST3/*.vst3 "$build"/Openwork*_artefacts/Release/CLAP/*.clap; do
    kind=$(basename "$(dirname "$p")")
    cp -R "$p" "$work/$kind/"
    if [ "$system" = macos ] && command -v codesign >/dev/null; then codesign --force --deep --sign - "$work/$kind/$(basename "$p")"; fi
    count=$((count + 1))
done
[ "$count" -eq 18 ] || { echo "expected 18 plugins, found $count" >&2; exit 1; }
cp LICENSE "$work/LICENSE.txt"
cp shared/fonts/OFL.txt "$work/licences/Figtree-OFL.txt"
cp libs/JUCE/LICENSE.md "$work/licences/JUCE.md"
cp libs/clap-juce-extensions/LICENSE.md "$work/licences/clap-juce-extensions.md"
cp libs/clap-juce-extensions/clap-libs/clap/LICENSE "$work/licences/clap.txt"
sed "s/@VERSION@/$version/" "packaging/$system/READ-ME.txt" > "$work/READ-ME.txt"
if [ "$system" = macos ]; then
    sed "s/@VERSION@/$version/" "packaging/macos/Install Openwork Suite.command" > "$work/Install Openwork Suite.command"
    chmod +x "$work/Install Openwork Suite.command"
fi
out=$(cd "$out" && pwd)
cd "$build/package"
case "$system" in
    linux)   tar -czf "$out/$name.tar.gz" "$name" ;;
    windows) 7z a -tzip -bso0 "$out/$name.zip" "$name" ;;
    macos)   zip -q -r -y "$out/$name.zip" "$name" ;;
esac
ls -l "$out"
