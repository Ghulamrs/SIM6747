#!/bin/sh
# tests/c6x-rcp-bits.sh - RCPDP and RSQRDP keep exactly eight mantissa bits (bits 51:44), as RCPSP keeps eight
# (bits 22:15): approxDp's mask (1.11; 1.10's 0xffffe000... kept seven). Worked by hand from the exact values:
#   1/3       = 3FD5 5555 5555 5555 -> 3FD5 5000 0000 0000      1/sqrt(3) = 3FE2 79A7 4590 331C -> 3FE2 7000 0000 0000
#   1/10      = 3FB9 9999 9999 999A -> 3FB9 9000 0000 0000      1/sqrt(2) = 3FE6 A09E 667F 3BCD -> 3FE6 A000 0000 0000
#   1/3.0f    = 3EAA AAAB           -> 3EAA 8000 (unchanged)
#   MVK 0,A4; MVK 0,A5; MVKH 0x40080000,A5 (3.0); MVK 0,A12; MVK 0,A13; MVKH 0x40240000,A13 (10.0);
#   MVK 0,A14; MVK 0,A15; MVKH 0x40000000,A15 (2.0); MVK 0,A3; MVKH 0x40400000,A3 (3.0f);
#   RCPDP A5:A4,A7:A6; RSQRDP A5:A4,A11:A10; RCPDP A13:A12,A17:A16; RSQRDP A15:A14,A19:A18; RCPSP A3,A20; NOP
SIM6747=${SIM6747:-./sim6747.exe}
printf 'c6x-rcp-bits: '
exec python3 "$(dirname "$0")/c6x-words.py" "$SIM6747" 80001000 17 \
    'A7=3fd55000 A6=0 A11=3fe27000 A10=0 A17=3fb99000 A16=0 A19=3fe6a000 A18=0 A20=3eaa8000' \
    02000028 02800028 02a00468 06000028 06800028 06a01268 07000028 07800028 07a00068 01800028 01a02068 \
    03148b60 05148ba0 08358b60 093dcba0 0a0c0f60
