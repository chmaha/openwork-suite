#!/bin/sh
set -eu
system=$1 build=$2 out=$3
family=${1%-arm64}
version=$(sh packaging/version.sh)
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
wanted=$(($(grep -c "^openwork_plugin(" CMakeLists.txt) * 2))
[ "$count" -eq "$wanted" ] || { echo "expected $wanted plugins, found $count" >&2; exit 1; }
cp LICENSE "$work/LICENSE.txt"
cp shared/fonts/OFL.txt "$work/licences/Figtree-OFL.txt"
cp libs/JUCE/LICENSE.md "$work/licences/JUCE.md"
cp libs/clap-juce-extensions/LICENSE.md "$work/licences/clap-juce-extensions.md"
cp libs/clap-juce-extensions/clap-libs/clap/LICENSE "$work/licences/clap.txt"
cp libs/opus/COPYING "$work/licences/opus.txt"
cp libs/lame/COPYING "$work/licences/lame.txt"
cp libs/faac/COPYING "$work/licences/faac.txt"
cp libs/faad2/COPYING "$work/licences/faad2.txt"
cp docs/SOURCES.md "$work/licences/Sources and credits.md"
sed "s/@VERSION@/$version/" "packaging/$family/READ-ME.txt" > "$work/READ-ME.txt"
case "$system" in
    linux-arm64)   sed -i -e "1s/Linux/Linux on ARM/" -e "s/^Needs a 64-bit PC with/Needs a 64-bit ARM computer (aarch64) with/" "$work/READ-ME.txt" ;;
    windows-arm64) sed -i -e "1s/Windows/Windows on ARM/" -e "s/^To install/Needs Windows 11 on an ARM computer. For Intel and AMD, use the other Windows download.\n\nTo install/" "$work/READ-ME.txt" ;;
esac
if [ "$system" = macos ]; then
    sed "s/@VERSION@/$version/" "packaging/macos/Install Openwork Suite.command" > "$work/Install Openwork Suite.command"
    chmod +x "$work/Install Openwork Suite.command"
fi
out=$(cd "$out" && pwd)
cd "$build/package"
case "$family" in
    linux)   tar -czf "$out/$name.tar.gz" "$name" ;;
    windows) 7z a -tzip -bso0 "$out/$name.zip" "$name" ;;
    macos)   zip -q -r -y "$out/$name.zip" "$name" ;;
esac
ls -l "$out"
