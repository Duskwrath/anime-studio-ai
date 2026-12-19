#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
local_sdk=${ANIME_QT_SDK_ROOT:-"$project_dir/build/qt-sdk/usr"}
if [ -d "$local_sdk/lib/x86_64-linux-gnu/qt6/plugins" ]; then
    qt_lib="$local_sdk/lib/x86_64-linux-gnu"
    export LD_LIBRARY_PATH="$qt_lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export QT_PLUGIN_PATH="$qt_lib/qt6/plugins"
    if [ -z "${QT_QPA_PLATFORM:-}" ] && [ -n "${WAYLAND_DISPLAY:-}" ] && [ -n "${DISPLAY:-}" ] && [ ! -e "$QT_PLUGIN_PATH/platforms/libqwayland-generic.so" ] && [ ! -e "$QT_PLUGIN_PATH/platforms/libqwayland-egl.so" ]; then
        export QT_QPA_PLATFORM=xcb
    fi
fi
if [ ! -x "$project_dir/build/anime-studio" ]; then
    echo 'Build anime-studio first using scripts/build.sh or CMake.' >&2
    exit 1
fi
exec "$project_dir/build/anime-studio" "$@"
