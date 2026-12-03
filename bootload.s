; Delve! boot loader: three boot sectors that load a XEX stored raw from sector 4 on, so
; the ATR needs no DOS. Handles INITAD (run after each segment that sets it, which is how
; the portrait banks get selected) and RUNAD (jumped to at the end).
;
; Lives at $0700-$087F; reads sectors into $0400 (the cassette buffer). Both are outside
; the $4000-$7FFF bank window and clear of the portrait stub at $0600-$06FF and the game
; at $2000 and up. It also switches BASIC off (the game needs RAM up to $BFFF) and
; reopens the screen there, so OPTION needn't be held at power-on.
;
; mkatr.py patches xexlen (bytes 9-11) with the XEX's length.

PORTB   = $D301
RAMTOP  = $6A
BASICF  = $03F8
RUNAD   = $02E0
INITAD  = $02E2
DDEVIC  = $0300
DUNIT   = $0301
DCOMND  = $0302
DBUFLO  = $0304
DBUFHI  = $0305
DAUX1   = $030A
DAUX2   = $030B
DSKINV  = $E453
CIOV    = $E456
ICCOM   = $0342
ICBAL   = $0344
ICBAH   = $0345
ICBLL   = $0348
ICBLH   = $0349
ICAX1   = $034A
ICAX2   = $034B
BUF     = $0400

ptr     = $CB              ; zero page free for user programs
endp    = $CD
        .segment "CODE"

        .byte 0            ; boot flags
        .byte 3            ; boot sectors
        .word $0700        ; load address
        .word noinit       ; DOSINI
        jmp start
xexlen: .byte 0, 0, 0      ; patched by mkatr.py
noinit: rts

sector: .word 4
bufpos: .byte 128
left:   .byte 0, 0, 0

start:  lda PORTB          ; BASIC off, all RAM to $BFFF, screen at the top
        ora #$02
        sta PORTB
        lda #1
        sta BASICF
        lda #$C0
        sta RAMTOP
        ldx #0
        lda #12            ; CLOSE E:
        sta ICCOM
        jsr CIOV
        ldx #0
        lda #3             ; OPEN E:
        sta ICCOM
        lda #<ename
        sta ICBAL
        lda #>ename
        sta ICBAH
        lda #12
        sta ICAX1
        lda #0
        sta ICAX2
        jsr CIOV
        ldx #0
        lda #9             ; PUT RECORD: the loading message
        sta ICCOM
        lda #<msg
        sta ICBAL
        lda #>msg
        sta ICBAH
        lda #<(msgend - msg)
        sta ICBLL
        lda #0
        sta ICBLH
        jsr CIOV

        lda xexlen
        sta left
        lda xexlen+1
        sta left+1
        lda xexlen+2
        sta left+2
        lda #0
        sta RUNAD
        sta RUNAD+1

segment:
        lda left           ; all of it read?
        ora left+1
        ora left+2
        bne @more
        jmp (RUNAD)
@more:  jsr getb
        sta ptr
        jsr getb
        sta ptr+1
        and ptr            ; $FFFF: a header, read the start again
        cmp #$FF
        beq segment
        jsr getb
        sta endp
        jsr getb
        sta endp+1
        lda #<noinit
        sta INITAD
        lda #>noinit
        sta INITAD+1
@copy:  jsr getb
        ldy #0
        sta (ptr),y
        lda ptr
        cmp endp
        bne @inc
        lda ptr+1
        cmp endp+1
        beq @done
@inc:   inc ptr
        bne @copy
        inc ptr+1
        bne @copy
@done:  lda INITAD
        cmp #<noinit
        bne @init
        lda INITAD+1
        cmp #>noinit
        beq segment
@init:  jsr doinit
        jmp segment
doinit: jmp (INITAD)

; The next byte of the XEX in A (X and Y kept).
getb:   txa
        pha
        ldx bufpos
        bpl @have
        jsr readsec
        ldx #0
@have:  lda BUF,x
        inx
        stx bufpos
        tax                ; keep the byte while counting down
        lda left
        bne @l0
        lda left+1
        bne @l1
        dec left+2
@l1:    dec left+1
@l0:    dec left
        txa
        sta tmp
        pla
        tax
        lda tmp
        rts
tmp:    .byte 0

; Reads `sector` into BUF and steps to the next; on a failure, tries again.
readsec:
        tya
        pha
        lda #4
        sta tries
@again: lda #$31
        sta DDEVIC
        lda #1
        sta DUNIT
        lda #$52           ; 'R'ead
        sta DCOMND
        lda #<BUF
        sta DBUFLO
        lda #>BUF
        sta DBUFHI
        lda sector
        sta DAUX1
        lda sector+1
        sta DAUX2
        jsr DSKINV
        bpl @ok
        dec tries
        bne @again
@fail:  lda #$34           ; give up: a red screen
        sta $D01A
        jmp @fail
@ok:    inc sector
        bne @n
        inc sector+1
@n:     pla
        tay
        rts
tries:  .byte 0

ename:  .byte "E:", $9B
msg:    .byte "Loading DELVE!...", $9B
msgend:
