#!/bin/sh
# Differential test of the scanline drawing (see video_equiv_test.c). Usage: sh video_equiv_test.sh [mutants]
# Needs a git checkout with the tag v0.9.23 for the reference copy of world_video.c.
set -e
HERE=$(cd "$(dirname "$0")" && pwd); SRC=$(cd "$HERE/../../.." && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
git -C "$SRC" show v0.9.23:src/world_video.c > "$W/ref.c"
REN="-Dworld_video_tile_pen=ref_world_video_tile_pen -Dworld_video_sprite_pen=ref_world_video_sprite_pen -Dworld_video_playfields=ref_world_video_playfields -Dworld_video_scanline=ref_world_video_scanline -Dworld_video_rgb=ref_world_video_rgb"
run () { # <world_video.c to test> <label>
	cc -O2 -fsigned-char -I"$SRC/src" $REN -c "$W/ref.c" -o "$W/ref.o" -w
	cc -O2 -fsigned-char -I"$SRC/src" -c "$1" -o "$W/new.o" -w
	cc -O2 -fsigned-char -I"$SRC/src" -c "$HERE/video_equiv_test.c" -o "$W/t.o" -w
	cc -O2 -fsigned-char -I"$SRC/src" -c "$SRC/src/world_view.c" -o "$W/view.o" -w
	cc "$W/t.o" "$W/new.o" "$W/ref.o" "$W/view.o" -o "$W/t"
	if "$W/t" "${3:-40000}" > "$W/out.txt"; then echo "$2: PASS: $(tail -1 "$W/out.txt")"; return 0; else echo "$2: FAIL: $(head -2 "$W/out.txt" | tr '\n' ' ')"; return 1; fi
}
run "$SRC/src/world_video.c" "real code" || exit 1
if [ "$1" = mutants ]; then
	n=0; bad=0
	for m in 's/behind_sprites || (half \&\& pen >= 8)/behind_sprites || (half \&\& pen >= 9)/' 's/flip ? spread_lsb : spread_msb/flip ? spread_msb : spread_lsb/' 's/(pen_y \& 7)/((pen_y + 1) \& 7)/' 's/+ half \* 16;/+ half * 8;/' 's/(px >> 3) \& 1\]/(px >> 4) \& 1]/' 's/run = 8 - (int)(sx \& 7)/run = 9 - (int)(sx \& 7)/' 's/first = sx \& 7/first = (sx + 1) \& 7/' 's/if (!pens \&\& layer != 2) { x += run; continue; }/if (!pens) { x += run; continue; }/'; do
		n=$((n + 1)); sed "$m" "$SRC/src/world_video.c" > "$W/mut.c"
		if cmp -s "$W/mut.c" "$SRC/src/world_video.c"; then echo "mutant $n: NOT APPLIED"; bad=1; continue; fi
		if run "$W/mut.c" "mutant $n" 4000 >/dev/null; then echo "mutant $n: NOT DETECTED"; bad=1; else echo "mutant $n: detected"; fi
	done
	[ $bad = 0 ] || exit 1
fi
