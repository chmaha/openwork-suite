#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
clap=${CLAP_INCLUDE:-$here/../../libs/clap-juce-extensions/clap-libs/clap/include}
out=${1:-$here/../../build/measure}
mkdir -p "$out"
g++ -std=c++20 -O2 -Wall -Wextra -isystem "$clap" "$here/claphost.cpp" -o "$out/claphost" -ldl -pthread
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -Wall -Wextra -isystem "$clap" "$here/claphost.cpp" -o "$out/claphost.exe" -static
