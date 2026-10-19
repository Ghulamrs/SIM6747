#!/bin/sh
# tests/c6x-map.sh - `--map core6x` (1.10): CORE6x's memory map, one RAM block 0x6800_0000-0xFFFF_FFFF.
# map/bigmem.out (cpp11 -O2 of map/bigmem.cpp, linked by map/link.cmd over the whole block) takes 1.5 GB from
# its heap at 0x6800_0000 and runs its code above 0xD000_0000: the C6747's map refuses to load it; CORE6x's runs
# it to the output in map/bigmem.expected, status 0.
SIM6747=${SIM6747:-./sim6747.exe}
D=$(dirname "$0")/map
out=$("$SIM6747" --run "$D/bigmem.out" 2>&1); st=$?
case "$out" in *"is not in the C6747's memory"*) ;; *) echo "c6x-map: FAILED - the C6747 map loaded it (status $st)"; exit 1 ;; esac
out=$("$SIM6747" --map core6x --run "$D/bigmem.out"); st=$?
[ $st -eq 0 ] || { echo "c6x-map: FAILED - status $st under --map core6x"; exit 1; }
[ "$out" = "$(cat "$D/bigmem.expected")" ] || { echo "c6x-map: FAILED - output differs"; printf '%s\n' "$out"; exit 1; }
out=$("$SIM6747" --map nope --run "$D/bigmem.out" 2>&1); st=$?
[ $st -eq 2 ] || { echo "c6x-map: FAILED - an unknown map gave status $st"; exit 1; }
echo "c6x-map: ok"
