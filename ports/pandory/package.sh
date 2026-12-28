#!/bin/sh
# Stage and zip the device package into <repo>/dist (run build.sh first): sh ports/pandory/package.sh [--sdk /opt/pandorydx]
set -e
SDK=/opt/pandorydx
[ "$1" = "--sdk" ] && SDK="$2"
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
T="$SDK/existing_toolchain_gcc_6.3.1_linaro/bin/arm-linux-gnueabihf"
BIN="${BIN:-$ROOT/build/pandory/bin/pandory/inthehunt/InTheHunt}"; ZIP="${ZIP:-$ROOT/dist/inthehunt.zip}"
[ -f "$BIN" ] || { echo "build first: sh $HERE/build.sh" >&2; exit 1; }
STAGE=$(mktemp -d); trap 'rm -rf "$STAGE"' EXIT
S="$STAGE/inthehunt"; mkdir -p "$S/pandory/inthehunt" "$S/roms_pandory/scripts" "$ROOT/dist"
cp "$BIN" "$S/pandory/inthehunt/InTheHunt"; "$T-strip" "$S/pandory/inthehunt/InTheHunt"
cp "$HERE/README.txt" "$S/pandory/inthehunt/"
cp -r "$ROOT/LICENSES" "$S/pandory/inthehunt/licenses"
cp "$HERE/inthehunt.sh" "$S/roms_pandory/scripts/inthehunt.sh"
chmod 755 "$S/pandory/inthehunt/InTheHunt" "$S/roms_pandory/scripts/inthehunt.sh"
rm -f "$ZIP"
(cd "$STAGE" && zip -r -X -q "$ZIP" inthehunt)
echo "Wrote $ZIP"
