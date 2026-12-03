; Delve! XEX: a stub the XEX loads first, at $9000 (the overlay region, unused until the
; game starts), so a plain XEX can fill the extended banks as it loads. mkxex.py calls it
; through INITAD:
;
;   $9000  setup:   BASIC off, RAM to $BFFF, the screen reopened up there (as bootload.s
;                   does), then the banks found exactly as the game will find them
;   $9003  next:    switches the next bank into $4000-$7FFF; the following data segments
;                   land in it. With no bank left it switches main memory back instead
;                   (prog.xex loads last and covers that).
;   $9006  restore: main memory back in the window
;
; The game knows it was loaded this way by the directory mkxex.py puts at $9700.

PORTB   = $D301
WINDOW  = $4000
RAMTOP  = $6A
BASICF  = $03F8
CIOV    = $E456
ICCOM   = $0342
ICBAL   = $0344
ICBAH   = $0345
ICBLL   = $0348
ICBLH   = $0349
ICAX1   = $034A
ICAX2   = $034B

        .segment "CODE"
        jmp setup
        jmp next
        jmp restore

setup:  lda PORTB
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
        lda #9             ; PUT RECORD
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
        lda PORTB
        sta main
        jsr _xmem_detect
        sta found
        lda #0
        sta nextb
        rts

next:   ldx nextb
        cpx found
        bcs restore
        inc nextb
        lda _xmem_banks,x
        sta PORTB
        rts

restore:
        lda main
        sta PORTB
        rts

        .include "detect.inc"

ename:  .byte "E:", $9B
msg:    .byte $9B, "  DELVE! is loading...", $9B
msgend:
main:   .res 1
found:  .res 1
nextb:  .res 1
_xmem_banks: .res 64
saved:  .res 64
orig:   .res 1
msave:  .res 1
idx:    .res 1
cnt:    .res 1
bank:   .res 1
