#!/bin/sh
# Builds and runs keys_test.c, then runs three mutants of pandory_keys.h that MUST fail (a test that cannot fail proves
# nothing). Run from anywhere: sh keys_test.sh
set -e
D=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
build() { cc -std=gnu11 -Wall -I"$1" -o "$2" "$D/keys_test.c" ; }
cp "$D/../pandory_keys.h" "$W/pandory_keys.h"; mkdir -p "$W/tests"; cp "$D/keys_test.c" "$W/tests/"
cc -std=gnu11 -Wall -o "$W/good" "$W/tests/keys_test.c"
"$W/good" && echo "REAL HEADER: PASS"
mutant() { # name sed-expression
    cp "$D/../pandory_keys.h" "$W/pandory_keys.h"
    sed -i "$2" "$W/pandory_keys.h"
    if cmp -s "$W/pandory_keys.h" "$D/../pandory_keys.h"; then echo "MUTANT $1: sed changed nothing"; exit 2; fi
    cc -std=gnu11 -o "$W/m" "$W/tests/keys_test.c" 2>/dev/null
    if "$W/m" > "$W/out" 2>&1; then echo "MUTANT $1: NOT DETECTED"; exit 1; fi
    echo "MUTANT $1: detected ($(grep -c FAIL "$W/out") FAIL lines)"
}
mutant "buttons 1 and 2 swapped" 's/k->down\[PK_B\] << 6 | k->down\[PK_A\] << 7/k->down[PK_A] << 6 | k->down[PK_B] << 7/'
mutant "hold-back of 10 ms" 's/PK_HOLD_MS = 100/PK_HOLD_MS = 10/'
mutant "chord does not cancel" 's/k->seq\[0\] = k->seq\[1\] = 0;/;/'
mutant "quit needs no Start" 's/sc == PK_D \&\& (k->down\[PK_1\] || k->down\[PK_2\])/sc == PK_D/'
