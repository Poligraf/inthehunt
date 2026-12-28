#!/bin/sh
# Profile-guided build for the Pandory DX. The profile is recorded on the cabinet (the game needs the user's ROM there).
#   sh ports/pandory/pgo.sh gen      build the training version and stage it as a zip (push it with pdx, play, stop the game)
#   sh ports/pandory/pgo.sh collect  fetch the profile from the cabinet (pdx) into the build folder
#   sh ports/pandory/pgo.sh use      build with the profile; the result is build/pgo/bin/pandory/inthehunt/InTheHunt
# Training: start the game from the training zip (launcher inthehunt.sh), play several minutes (title, menus, levels, music,
# explosions), then stop it with SIGTERM (pdx stop or pdx test): the program writes <game folder>/gcov before it exits.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../.." && pwd)
SDK=/opt/pandorydx
OUT="$ROOT/build/pgo"
PDX="$SDK/ports/devlink/src/pc/pdx"
configure () {
	LAUNCH=""; command -v ccache >/dev/null 2>&1 && LAUNCH="-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
	cmake -S "$HERE" -B "$OUT" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$HERE/linaro_armhf.cmake" -DCMAKE_BUILD_TYPE=Release \
		-DPANDORY_SDK="$SDK" -DINTHEHUNT_PGO="$1" $LAUNCH >/dev/null
	cmake --build "$OUT"
}
case "$1" in
gen)
	find "$OUT" -name '*.gcda' -delete 2>/dev/null || true
	configure gen
	mkdir -p "$ROOT/dist"
	BIN="$OUT/bin/pandory/inthehunt/InTheHunt" ZIP="$ROOT/dist/inthehunt-pgo-train.zip" sh "$HERE/package.sh"
	echo "Training zip: $ROOT/dist/inthehunt-pgo-train.zip (never a release)"
	;;
collect)
	find "$OUT" -name '*.gcda' -delete 2>/dev/null || true
	T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
	# the box has no base64: one tar file on the card, fetched with pdx pull, then removed again
	"$PDX" sh 'cd /media/usb0/pandory/inthehunt && tar cf gcov.tar gcov'
	"$PDX" pull /media/usb0/pandory/inthehunt/gcov.tar "$T/gcov.tar"
	"$PDX" sh 'rm -f /media/usb0/pandory/inthehunt/gcov.tar'
	# the profile paths repeat the build machine's absolute (real) path of the build folder: copy them back there
	mkdir -p "$T/x" && tar xf "$T/gcov.tar" -C "$T/x"
	REAL=$(cd "$OUT" && pwd -P)
	[ -d "$T/x/gcov$REAL" ] || { echo "no profile for $REAL in the tar (found: $(cd "$T/x/gcov" && find . -maxdepth 6 -type d | head -3))" >&2; exit 1; }
	cp -r "$T/x/gcov$REAL/." "$OUT/"
	echo "profiles: $(find "$OUT" -name '*.gcda' | wc -l)"
	;;
use)
	[ "$(find "$OUT" -name '*.gcda' | wc -l)" -gt 0 ] || { echo "no profiles in $OUT: run gen, train on the cabinet, then collect" >&2; exit 1; }
	configure use
	echo "built with profile: $OUT/bin/pandory/inthehunt/InTheHunt"
	;;
*) echo "usage: sh ports/pandory/pgo.sh gen|collect|use" >&2; exit 2 ;;
esac
