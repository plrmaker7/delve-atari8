; Delve! Atari demo: extended (banked) memory for XL/XE machines with up to 1 MB.
;
; The extra RAM appears 16 KB at a time in the window $4000-$7FFF, selected by PORTB.
; Everything that runs or is touched while a bank is switched in must live outside
; that window, so this code goes in LOWCODE/LOWBSS (linked right after the startup
; code at $2000) and data moves through a fixed buffer in page 6.
;
; Detection first saves the byte at $4000 under every PORTB combination and puts them
; all back afterwards, so data the XEX loader already placed in the banks survives.
; It writes a marker into every PORTB combination (bit 0 = OS ROM on, bit 4 = 0
; for CPU access to extended RAM, the other six bits free), marks main memory, then
; reads them back: aliased combinations and the main-memory fallthrough of machines
; without extra RAM fail the read-back, so what's left is one entry per real bank (the
; highest PORTB combination that reaches it, so BASIC and self-test stay off).
; Up to 64 banks = 1024 KB (a "1088K" machine: 64 KB main + 1 MB extended).

        .export _xmem_detect, _xmem_read, _xmem_write, _xmem_banks, _dli_text, _dli_cols
        .import popa, popax

PORTB   = $D301
WINDOW  = $4000
XBUF    = $0600            ; page 6: free for user programs, outside the window

        .segment "ZEROPAGE"
ptr:    .res 2

        .segment "LOWBSS"
_xmem_banks: .res 64       ; PORTB value for each bank found
saved:  .res 64            ; each combination's byte at $4000 before detection
orig:   .res 1
msave:  .res 1
idx:    .res 1
cnt:    .res 1
bank:   .res 1
len:    .res 1

        .segment "LOWCODE"
        .include "detect.inc"

; Shared setup: pops (portb, offset), len in A. Leaves ptr = $4000 + offset.
args:   sta len
        jsr popax          ; offset within the bank (0-$3FFF)
        clc
        sta ptr
        txa
        adc #>WINDOW
        sta ptr+1
        jsr popa           ; PORTB value for the bank
        sta bank
        rts

; void __fastcall__ xmem_read(unsigned char portb, unsigned offset, unsigned char len)
; Copies len bytes (1-255) from the bank to XBUF ($0600).
_xmem_read:
        jsr args
        php
        sei
        lda PORTB
        sta orig
        lda bank
        sta PORTB
        ldy #0
@c:     lda (ptr),y
        sta XBUF,y
        iny
        cpy len
        bne @c
        lda orig
        sta PORTB
        plp
        rts

; void __fastcall__ xmem_write(unsigned char portb, unsigned offset, unsigned char len)
; Copies len bytes (1-255) from XBUF ($0600) into the bank.
_xmem_write:
        jsr args
        php
        sei
        lda PORTB
        sta orig
        lda bank
        sta PORTB
        ldy #0
@c:     lda XBUF,y
        sta (ptr),y
        iny
        cpy len
        bne @c
        lda orig
        sta PORTB
        plp
        rts


; Display-list interrupts: the colours (and no GTIA mode) for the lines below. dli_cols
; holds three sets of COLPF0, COLPF1, COLPF2, COLBK, picked by where the beam is (VCOUNT,
; scanline / 2): below 63 the first, below 85 the second, then the third. Screens
; with one DLI (title, portraits, map) set all three the same; the dungeon screen has
; three (captions, log, prompt). The OS puts the graphics colours back every vertical blank.
WSYNC   = $D40A
VCOUNT  = $D40B
COLPF0  = $D016
COLPF1  = $D017
COLPF2  = $D018
COLBK   = $D01A
PRIOR   = $D01B

        .segment "LOWCODE"
_dli_cols: .byte $0E, $0C, $90, $90, $0E, $0C, $90, $90, $0E, $0C, $90, $90
_dli_text:
        pha
        txa
        pha
        ldx #0
        lda VCOUNT
        cmp #63            ; the dungeon screen's DLIs come at VCOUNT 59, 67 and 103
        bcc @go
        ldx #4
        cmp #85
        bcc @go
        ldx #8
@go:    lda #0             ; GTIA mode off first: the next line may be text
        sta WSYNC
        sta PRIOR
        lda _dli_cols+3,x
        sta COLBK
        lda _dli_cols+2,x
        sta COLPF2
        lda _dli_cols+1,x
        sta COLPF1
        lda _dli_cols,x
        sta COLPF0
        pla
        tax
        pla
        rti
