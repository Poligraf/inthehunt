#!/bin/sh
# Device build: sh ports/pandory/build.sh [--sdk /opt/pandorydx]
set -e
SDK=/opt/pandorydx
[ "$1" = "--sdk" ] && SDK="$2"
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
LAUNCH=""; command -v ccache >/dev/null 2>&1 && LAUNCH="-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
cmake -S "$HERE" -B "$ROOT/build/pandory" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$HERE/linaro_armhf.cmake" -DCMAKE_BUILD_TYPE=Release -DPANDORY_SDK="$SDK" $LAUNCH
cmake --build "$ROOT/build/pandory"
echo "Built $ROOT/build/pandory/bin/pandory/inthehunt/InTheHunt"
