#!/bin/bash
# build.sh OUT [ENGINE]: the whole game as a 32-bit PC program that plays by
# itself. CHECKED=1 adds AddressSanitizer, UndefinedBehaviorSanitizer and a
# memory manager that they can follow. Otherwise the game's own is used.
# EXTRA adds options for the compiler.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(realpath -m "$1") engine=$(realpath "${2:-$here/../../engine}")
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
cp -r "$engine"/{src,vendor,art,ui} "$work"; cd "$work"
D=vendor/doom/linuxdoom-1.10
# The parts that talk to the console are in stubs.c.
rm -f $D/{i_main,i_video,i_sound,i_system,i_net,m_swap,z_zone}.c src/{i_main,i_video,i_sound,i_system,i_net,n64_compat,n64_fixed,fdmix,fdbank,fdsave,fdmodel,fdclock,fdpace}.c
[ "$CHECKED" = 1 ] || cp "$engine/$D/z_zone.c" $D/
cp "$here/play.inc" src/fdtest.inc
python3 -B "$here/adapt.py"
# Single precision as on the console
F="-m32 -msse2 -mfpmath=sse -std=gnu11 -g -O2 -w -fcommon -fwrapv -fno-strict-aliasing -DNORMALUNIX -DLINUX -DFD_TEST -DFD_PROJECTION_CACHE -DFDHOST -I$here/inc -I$D -Isrc -include string.h -include strings.h -Dstrupr=doom_strupr $EXTRA"
S=
if [ "$CHECKED" = 1 ]; then
    S="-fsanitize=address,undefined"
    F="${F/-O2/-O1} -DFD_ASAN $S -fno-sanitize=shift,alignment,signed-integer-overflow -fsanitize-recover=all"
    zone=$here/zone_checked.c
else zone=$here/zone_console.c; fi
mkdir o
one(){ x=; case $1 in */r_*.c|*/fdscene.c|*/p_map.c|*/p_maputl.c) x=-DFD_RENDER_FAST;; esac; gcc $F $x -c "$1" -o "o/$(basename "$1" .c).o"; }
export -f one; export F
printf '%s\n' src/*.c $D/*.c "$here/stubs.c" "$zone" | xargs -P"${JOBS:-2}" -I{} bash -c 'one {}'
gcc -m32 $S o/*.o -o "$out" -lm
