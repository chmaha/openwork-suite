#!/bin/sh
set -eu
version=$(sh packaging/version.sh)
cat <<END
One download for each system. Each holds every plugin as VST3 and CLAP. READ-ME.txt says how to install them.

| System | Download |
|---|---|
| Linux, Intel and AMD | Openwork-Suite-$version-linux.tar.gz |
| Linux, ARM | Openwork-Suite-$version-linux-arm64.tar.gz |
| Windows, Intel and AMD | Openwork-Suite-$version-windows.zip |
| Windows, ARM | Openwork-Suite-$version-windows-arm64.zip |
| macOS, Apple and Intel | Openwork-Suite-$version-macos.zip |

| Plugin | Version |
|---|---|
END
sed -n 's/^openwork_plugin([a-z]* [A-Za-z]* "\([^"]*\)".* VERSION \([0-9.]*\) .*/| \1 | \2 |/p' CMakeLists.txt
