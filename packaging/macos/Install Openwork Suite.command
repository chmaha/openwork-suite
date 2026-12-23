#!/bin/sh
here=$(cd "$(dirname "$0")" && pwd)
plugins="$HOME/Library/Audio/Plug-Ins"
set -e
echo "Openwork Suite @VERSION@"
echo "Installing the VST3 and CLAP plugins into $plugins"
mkdir -p "$plugins/VST3" "$plugins/CLAP"
for p in "$here"/VST3/*.vst3 "$here"/CLAP/*.clap; do
    kind=$(basename "$(dirname "$p")")
    name=$(basename "$p")
    rm -rf "$plugins/$kind/$name"
    cp -R "$p" "$plugins/$kind/$name"
    xattr -dr com.apple.quarantine "$plugins/$kind/$name" 2>/dev/null || true
    echo "  $kind/$name"
done
echo "Done. Rescan plugins in your DAW."
