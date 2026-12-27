#!/bin/sh
sed -n 's/^project(.*VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt
