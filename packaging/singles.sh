#!/bin/sh
set -eu
system=$1 bundle=$(cd "$2" && pwd) out=$3
mkdir -p "$out"
out=$(cd "$out" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
count=0
for vst in "$bundle"/VST3/*.vst3; do
    plugin=$(basename "$vst" .vst3)
    version=$(sed -n "s/^openwork_plugin([a-z]* [A-Za-z]* \"$plugin\".* VERSION \([0-9.]*\) .*/\1/p" CMakeLists.txt)
    [ -n "$version" ] || { echo "no version for $plugin" >&2; exit 1; }
    name="$(echo "$plugin" | tr ' ' '-')-$version-$system"
    mkdir -p "$work/$name/VST3" "$work/$name/CLAP"
    cp -R "$vst" "$work/$name/VST3/"
    cp -R "$bundle/CLAP/$plugin.clap" "$work/$name/CLAP/"
    cp -R "$bundle/licences" "$bundle/LICENSE.txt" "$work/$name/"
    sed -e "s/^Openwork Suite [0-9.]* for/$plugin $version for/" -e "s/^Fifteen plugins: .*/$plugin as VST3 and CLAP./" -e "s/^They run on/It runs on/" -e "s/so they do not work/so it does not work/" -e "s/Install Openwork Suite.command/Install $plugin.command/" -e "s/^The plugins are not registered with Apple, so macOS may refuse to open them if you/The plugin is not registered with Apple, so macOS may refuse to open it if you/" -e "s/^copy them by hand\. The install script clears the download mark for these plugins only\./copy it by hand. The install script clears the download mark for this plugin only./" "$bundle/READ-ME.txt" > "$work/$name/READ-ME.txt"
    if [ "$system" = macos ]; then
        sed -e "s/Openwork Suite [0-9.]*/$plugin $version/" -e "s/the VST3 and CLAP plugins into/VST3 and CLAP into/" "$bundle/Install Openwork Suite.command" > "$work/$name/Install $plugin.command"
        chmod +x "$work/$name/Install $plugin.command"
    fi
    case "$system" in
        linux*) tar -C "$work" -czf "$out/$name.tar.gz" "$name" ;;
        *)     rm -f "$out/$name.zip"; (cd "$work" && zip -q -r -y "$out/$name.zip" "$name") ;;
    esac
    rm -rf "${work:?}/$name"
    count=$((count + 1))
done
wanted=$(grep -c "^openwork_plugin(" CMakeLists.txt)
[ "$count" -eq "$wanted" ] || { echo "expected $wanted plugins, packed $count" >&2; exit 1; }
