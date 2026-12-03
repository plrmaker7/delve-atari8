; Bank detection, shared by xmem.s (the game) and xexstub.s (the XEX loader's stub), so
; both list the banks in the same order. Needs: _xmem_banks (64), saved (64), orig,
; msave, idx, cnt, bank.


; PORTB value for candidate index A (0-63): spread its 6 bits over bits 1,2,3,5,6,7.
cand:   pha
        and #$07           ; bits 0-2 -> PORTB bits 1-3
        asl a
        sta tmp
        pla
        and #$38           ; bits 3-5 -> PORTB bits 5-7
        asl a
        asl a
        ora tmp
        ora #$01           ; keep the OS ROM in (bit 4 stays 0: CPU sees extended RAM)
        rts
tmp:    .byte 0

; unsigned char xmem_detect(void): number of 16 KB banks (0-64); fills xmem_banks.
_xmem_detect:
        php
        sei
        lda PORTB
        sta orig
        lda WINDOW         ; main memory's byte at $4000 (may be our own program)
        sta msave
        ldx #63
@s:     stx idx
        txa
        jsr cand
        sta PORTB
        ldx idx
        lda WINDOW
        sta saved,x
        dex
        bpl @s
        lda orig
        sta PORTB
        ldx #0             ; markers in rising order: of PORTB values that reach the same
@w:     stx idx            ; bank, the highest wins, which keeps BASIC and the self-test
        txa                ; ROM switched off (a 130XE ignores those bits for banking, and
        jsr cand           ; the self-test ROM would cover $5000-$57FF of the window)
        sta PORTB
        lda idx
        sta WINDOW
        ldx idx
        inx
        cpx #64
        bne @w
        lda orig
        sta PORTB
        lda #$FF           ; marks main memory: never a candidate index
        sta WINDOW
        lda #0
        sta cnt
        ldx #0
@r:     stx idx
        txa
        jsr cand
        sta PORTB
        sta bank
        lda WINDOW
        cmp idx
        bne @n
        ldy cnt
        lda bank
        sta _xmem_banks,y
        inc cnt
@n:     ldx idx
        inx
        cpx #64
        bne @r
        ldx #63            ; put every bank's byte back (aliases all get the same value)
@p:     stx idx
        txa
        jsr cand
        sta PORTB
        ldx idx
        lda saved,x
        sta WINDOW
        dex
        bpl @p
        lda orig
        sta PORTB
        lda msave
        sta WINDOW
        plp
        lda cnt
        ldx #0
        rts

