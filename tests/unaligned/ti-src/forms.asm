; forms.asm - the assembly half of sim6747's unaligned test: the 16-bit forms of LDNW, STNW, LDNDW and STNDW -
; fourteen of the sixteen: all four of LDNW and STNW, and of LDNDW and STNDW the three that TI's assembler writes
; (the register-indexed doubleword form, *ptr(src1), it writes in 32 bits; that form had its flag before 1.12) -
; on an address that is not word-aligned. Assembled by TI's cl6x (build.cmd), which writes each of these
; instructions in its 16-bit form - dis6x shows them so; GRIDE's asm6x writes them in 32 bits. Each function
; has a section of its own, which begins a fetch packet: TI's assembler then compacts every one of them (it leaves
; some in 32 bits otherwise; `.align` would do it too, but its R_C6000_ALIGN marks are not read by lnk6x 1.10).
; The three cl6x (8.2.2, 8.3.13, 8.5.0) assemble this file to the same instructions.
        .sect   ".text:ldnw_forms"
        .global ldnw_forms
ldnw_forms:                     ; A4 = p, B4 = out (word-aligned)
        MV      .L1     A4,A6
        LDNW    .D1T1   *A6[1],A0           ; Doff4: out[0] = p+4
        MV      .L1     A4,A6
        MVK     .S1     2,A5
        LDNW    .D1T1   *A6[A5],A1          ; Dind: out[1] = p+8
        MV      .L1     A4,A6
        LDNW    .D1T1   *A6++[1],A2         ; Dinc: out[2] = p, then A6 = p+4
        NOP     4
        LDNW    .D1T1   *A6,A3              ; out[3] = p+4
        MV      .L1     A4,A7
        ADDK    .S1     16,A7
        LDNW    .D1T1   *--A7[1],A5         ; Ddec: A7 = p+12, then out[4] = p+12
        NOP     4
        STW     .D2T1   A0,*B4[0]
        STW     .D2T1   A1,*B4[1]
        STW     .D2T1   A2,*B4[2]
        STW     .D2T1   A3,*B4[3]
        STW     .D2T1   A5,*B4[4]
        SUB     .L1     A7,A4,A0
        STW     .D2T1   A0,*B4[5]           ; out[5] = 12, the pointer's step
        BNOP    .S2     B3,5

        .sect   ".text:stnw_forms"
        .global stnw_forms
stnw_forms:                     ; A4 = p, B4 = v; returns 12, the pointer's step
        MV      .L1     A4,A6
        ADD     .L2     B4,1,B6
        MVK     .S1     2,A5
        STNW    .D1T2   B6,*A6[A5]          ; Dind: p+8 = v+1
        MV      .L2     B4,B6
        STNW    .D1T2   B6,*A6[1]           ; Doff4: p+4 = v
        ADD     .L2     B4,2,B6
        STNW    .D1T2   B6,*A6++[1]         ; Dinc: p = v+2, then A6 = p+4
        ADD     .L2     B4,3,B6
        ADDK    .S1     12,A6               ; A6 = p+16
        STNW    .D1T2   B6,*--A6[1]         ; Ddec: A6 = p+12, then p+12 = v+3
        NOP     4
        SUB     .L1     A6,A4,A4
        BNOP    .S2     B3,5

        .sect   ".text:ldndw_forms"
        .global ldndw_forms
ldndw_forms:                    ; A4 = p, B4 = out (word-aligned)
        MV      .L1     A4,A6
        LDNDW   .D1T1   *A6(8),A1:A0        ; Doff4dw: out[0..1] = p+8
        NOP     4
        STW     .D2T1   A0,*B4[0]
        STW     .D2T1   A1,*B4[1]
        MV      .L1     A4,A6
        LDNDW   .D1T1   *A6++[1],A1:A0      ; Dincdw: out[2..3] = p, then A6 = p+8
        NOP     4
        STW     .D2T1   A0,*B4[2]
        STW     .D2T1   A1,*B4[3]
        LDNDW   .D1T1   *A6(0),A1:A0        ; out[4..5] = p+8
        NOP     4
        STW     .D2T1   A0,*B4[4]
        STW     .D2T1   A1,*B4[5]
        ADDK    .S1     16,A6               ; A6 = p+24
        LDNDW   .D1T1   *--A6[1],A1:A0      ; Ddecdw: A6 = p+16, then out[6..7] = p+16
        NOP     4
        STW     .D2T1   A0,*B4[6]
        STW     .D2T1   A1,*B4[7]
        SUB     .L1     A6,A4,A0
        STW     .D2T1   A0,*B4[8]           ; out[8] = 16, the pointer's step
        BNOP    .S2     B3,5

        .sect   ".text:stndw_forms"
        .global stndw_forms
stndw_forms:                    ; A4 = p, B4 = v; returns 16, the pointer's step
        MV      .L1     A4,A6
        MV      .L1X    B4,A0
        ADD     .L1X    B4,1,A1
        STNDW   .D1T1   A1:A0,*A6(8)        ; Doff4dw: p+8 = v, p+12 = v+1
        ADD     .L1X    B4,2,A0
        ADD     .L1X    B4,3,A1
        STNDW   .D1T1   A1:A0,*A6++[1]      ; Dincdw: p = v+2, p+4 = v+3, then A6 = p+8
        ADD     .L1X    B4,4,A0
        ADD     .L1X    B4,5,A1
        ADDK    .S1     16,A6               ; A6 = p+24
        STNDW   .D1T1   A1:A0,*--A6[1]      ; Ddecdw: A6 = p+16, then p+16 = v+4, p+20 = v+5
        NOP     4
        SUB     .L1     A6,A4,A4
        BNOP    .S2     B3,5
