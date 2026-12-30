#!/bin/bash
# play.sh PROGRAM OUT "SKILLS" SEEDS [STEPS]: random play on all 100 maps, one
# line for each game. The programs come from build.sh.
export P=$(realpath "$1") TICS=${5:-6000} CART=${CART:-$(cd "$(dirname "$0")/../.." && pwd)/engine/filesystem/cart}
export ASAN_OPTIONS=detect_leaks=0:halt_on_error=0 UBSAN_OPTIONS=print_stacktrace=0 LOGS=$(mktemp -d)
one(){
    l=$LOGS/$1-$2-$3-$4-$5-$6
    timeout -k 5 1200 "$P" "$@" > "$l" 2>&1; r=$?
    echo "$* exit $r reports $(grep -ac 'ERROR: Addr\|runtime error' "$l") $(grep -a 'I_Error\|DONE' "$l" | tail -1)"
    grep -aq 'ERROR: Addr\|runtime error' "$l" && [ -n "$KEEP" ] && cp "$l" "$KEEP/"
    rm "$l"
}
export -f one
for seed in $(seq "$4"); do
    for pads in ${PADS_DM:-4}; do for m in $(seq 32); do echo "2 1 $m $pads 2 $seed"; done; done
    for skill in $3; do
        for e in 1 2 3 4; do for m in $(seq 9); do echo "0 $e $m 1 $skill $seed"; done; done
        for m in $(seq 32); do echo "1 1 $m 1 $skill $seed"; done
    done
done | xargs -P"${JOBS:-2}" -L1 bash -c 'one "$@"' _ | sort > "$2"
rmdir "$LOGS"
