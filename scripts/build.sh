#!/bin/sh
set -eu
project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
local_sdk=${ANIME_QT_SDK_ROOT:-"$project_dir/build/qt-sdk/usr"}
if [ -x "$local_sdk/bin/cmake" ]; then
    qt_lib="$local_sdk/lib/x86_64-linux-gnu"
    export PATH="$local_sdk/bin:$PATH"
    export LD_LIBRARY_PATH="$qt_lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    export QT_PLUGIN_PATH="$qt_lib/qt6/plugins"
    cmake -S "$project_dir" -B "$project_dir/build" -G Ninja \
        -DCMAKE_PREFIX_PATH="$local_sdk" -DCMAKE_LIBRARY_PATH="$qt_lib" \
        -DCMAKE_INCLUDE_PATH="$local_sdk/include" -DQT_HOST_PATH="$local_sdk"
else
    cmake -S "$project_dir" -B "$project_dir/build" -G Ninja
fi
cmake --build "$project_dir/build" --parallel "${ANIME_BUILD_JOBS:-3}"
ctest --test-dir "$project_dir/build" --output-on-failure
