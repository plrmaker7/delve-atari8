; Delve! Atari: read one 128-byte sector from drive 1 into XBUF ($0600) through the OS
; (DSKINV), with a few retries. The OS's serial I/O borrows POKEY voices 3 and 4 and
; AUDCTL; afterwards they're put back the way the sound engine wants them.
;
; unsigned char __fastcall__ disk_read(unsigned sector): returns the status (1 = ok).
; unsigned char __fastcall__ disk_write(unsigned sector): XBUF to the sector ('W'rite with
; verify); fails on a write-protected disk.

        .export _disk_read, _disk_write

DDEVIC  = $0300
DUNIT   = $0301
DCOMND  = $0302
DSTATS  = $0303
DBUFLO  = $0304
DBUFHI  = $0305
DAUX1   = $030A
DAUX2   = $030B
DSKINV  = $E453
AUDC3   = $D205
AUDC4   = $D207
AUDCTL  = $D208

        .segment "LOWBSS"
tries:  .res 1
cmd:    .res 1

        .segment "LOWCODE"
_disk_write:
        ldy #$57           ; 'W'rite
        bne io
_disk_read:
        ldy #$52           ; 'R'ead
io:     sty cmd
        sta DAUX1
        stx DAUX2
        lda #4
        sta tries
@again: lda #$31
        sta DDEVIC
        lda #1
        sta DUNIT
        lda cmd            ; DSKINV sets the direction from the command
        sta DCOMND
        lda #$00
        sta DBUFLO
        lda #$06
        sta DBUFHI
        jsr DSKINV
        tya
        bpl @done
        dec tries
        bne @again
@done:  pha
        lda #0
        sta AUDCTL
        sta AUDC3
        sta AUDC4
        pla
        ldx #0
        rts
