; Delve! Atari demo: sound effects and the title tune on POKEY, run from the deferred
; vertical-blank interrupt (60 times a second, also while the game waits for a key).
;
; Voices: 1 = tune melody, 2 = tune bass, 4 = effects. All of this (code and data) is in
; LOWCODE, below $4000, so it keeps working while a bank is switched into $4000-$7FFF.
;
; An effect is a list of steps: frames, AUDF (pitch), AUDC (distortion | volume); 0 ends it.
; Pitches are for POKEY's 64 kHz clock: f = 63921 / (2 * (AUDF + 1)).
; The tune is rows of (melody, bass) AUDF values, one row per eighth note; 0 = no new note.

        .export _sfx_play, _sfx_busy, _music_on, _music_off, _sound_init

AUDF1   = $D200
AUDC1   = $D201
AUDF2   = $D202
AUDC2   = $D203
AUDF4   = $D206
AUDC4   = $D207
AUDCTL  = $D208
SKCTL   = $D20F
SETVBV  = $E45C
VVBLKI  = $0222
XITVBV  = $E462
TEMPO   = 9                ; frames per eighth note

        .segment "ZEROPAGE"
sptr:   .res 2             ; the effect step being played

        .segment "LOWBSS"
oldvbi: .res 2             ; the OS's immediate VBI, which ours chains to
_sfx_busy: .res 1          ; frames left in the current step (0 = quiet)
mon:    .res 1             ; tune playing
mrow:   .res 1
mtime:  .res 1
v1:     .res 1             ; melody volume (decays)
v2:     .res 1             ; bass volume
tick:   .res 1

        .segment "LOWCODE"

; void sound_init(void): hook the deferred VBI (sound) and the immediate one (screen).
_sound_init:
        lda #0
        sta AUDCTL
        sta _sfx_busy
        sta mon
        lda VVBLKI
        sta oldvbi
        lda VVBLKI+1
        sta oldvbi+1
        ldy #<ivbi
        ldx #>ivbi
        lda #6             ; immediate VBI
        jsr SETVBV
        ldy #<vbi
        ldx #>vbi
        lda #7             ; deferred VBI
        jmp SETVBV

; The DLIs change the colours and PRIOR (GTIA mode) part way down the screen, and the OS
; puts the top-of-screen values back in the second half of its VBI, which it skips while
; disk I/O is going on (CRITIC set). On a real drive that's long enough to see: the top of
; the screen flickers in the bottom's colours, without GTIA mode. So the immediate VBI,
; which always runs, copies the shadows to the hardware first.
ivbi:
        ldx #8
@col:   lda $02C0,x        ; PCOLR0-3, COLOR0-4
        sta $D012,x
        dex
        bpl @col
        lda $026F          ; GPRIOR
        sta $D01B
        lda $022F          ; SDMCTL
        sta $D400
        lda $0230          ; SDLSTL/H
        sta $D402
        lda $0231
        sta $D403
        lda $02F4          ; CHBAS
        sta $D409
        jmp (oldvbi)

; Disk I/O leaves POKEY set up for the serial port (AUDCTL $28: voices 3 and 4 joined
; at 1.79 MHz, i.e. voice 4 far above hearing), so put it back before every effect and tune.
quiet:
        lda #0
        sta AUDCTL
        lda #3
        sta SKCTL
        rts

; void __fastcall__ sfx_play(unsigned char n)
_sfx_play:
        asl a
        tax
        jsr quiet
        php
        sei
        lda sfx_table,x
        sta sptr
        lda sfx_table+1,x
        sta sptr+1
        lda #1             ; next frame starts step 0
        sta _sfx_busy
        plp
        rts

; void music_on(void) / music_off(void)
_music_on:
        jsr quiet
        sta mrow
        sta v1
        sta v2
        lda #1
        sta mtime
        sta mon
        rts
_music_off:
        lda #0
        sta mon
        sta AUDC1
        sta AUDC2
        rts

vbi:
        ; --- effect on voice 4
        lda _sfx_busy
        beq @music
        dec _sfx_busy
        bne @music
        ldy #0
        lda (sptr),y       ; frames; 0 = done
        beq @sfxend
        sta _sfx_busy
        iny
        lda (sptr),y
        sta AUDF4
        iny
        lda (sptr),y
        sta AUDC4
        clc
        lda sptr
        adc #3
        sta sptr
        bcc @music
        inc sptr+1
        bcs @music
@sfxend:
        sta AUDC4

        ; --- the tune on voices 1 and 2
@music: lda mon
        beq @done
        dec mtime
        bne @decay
        lda #TEMPO
        sta mtime
        lda mrow
        asl a
        tay
        lda tune,y         ; melody
        beq @bass
        sta AUDF1
        lda #8
        sta v1
@bass:  lda tune+1,y
        beq @next
        sta AUDF2
        lda #5
        sta v2
@next:  inc mrow
        lda mrow
        cmp #TUNE_ROWS
        bne @decay
        lda #0
        sta mrow
@decay: inc tick
        lda tick
        and #1             ; melody fades every 2nd frame
        bne @b
        lda v1
        beq @b
        dec v1
@b:     lda tick
        and #7             ; bass every 8th, never below 2 while it holds
        bne @out
        lda v2
        cmp #3
        bcc @out
        dec v2
@out:   lda v1
        ora #$A0           ; pure tone
        sta AUDC1
        lda v2
        ora #$A0
        sta AUDC2
@done:  jmp XITVBV

; --- notes (64 kHz clock) ---------------------------------------------------------------
C3 = 243
D3 = 217
E3 = 193
F3 = 182
G3 = 162
A3 = 144
E4 = 96
F4 = 90
G4 = 81
GS4 = 76
A4 = 72
B4 = 64
C5 = 60
D5 = 53
E5 = 47

; --- the title tune: A minor, Am | F | G | E, twice with a different ending -------------
tune:
        .byte A4,A3, 0,0,   C5,0,  0,0,   E5,A3, 0,0,   D5,0,  C5,0
        .byte F4,F3, 0,0,   A4,0,  0,0,   C5,F3, 0,0,   B4,0,  A4,0
        .byte G4,G3, 0,0,   B4,0,  0,0,   D5,G3, 0,0,   C5,0,  B4,0
        .byte GS4,E3, 0,0,  B4,0,  0,0,   E5,E3, 0,0,   0,0,   0,0
        .byte A4,A3, 0,0,   C5,0,  0,0,   E5,A3, 0,0,   D5,0,  C5,0
        .byte F4,F3, 0,0,   A4,0,  0,0,   C5,F3, 0,0,   B4,0,  A4,0
        .byte E4,E3, 0,0,   GS4,0, 0,0,   B4,E3, 0,0,   GS4,0, E4,0
        .byte A4,A3, 0,0,   0,0,   0,0,   0,0,   0,0,   0,0,   0,0
TUNE_ROWS = (* - tune) / 2

; --- effects (order matches SFX_* in delve.h) -------------------------------------------
sfx_table:
        .word fx_dice, fx_hit, fx_miss, fx_hurt, fx_magic, fx_trap, fx_gold, fx_win, fx_die
fx_dice:  .byte 2,$20,$86, 2,$48,$84, 2,$18,$86, 3,$58,$83, 2,$30,$85, 3,$60,$82, 0
fx_hit:   .byte 3,$F0,$8C, 3,$F8,$88, 4,$FF,$84, 0
fx_miss:  .byte 2,$30,$A6, 2,$40,$A5, 2,$50,$A4, 3,$68,$A2, 0
fx_hurt:  .byte 4,$C0,$CC, 4,$E0,$C8, 6,$FF,$C4, 0
fx_magic: .byte 2,$3C,$A8, 2,$30,$A8, 2,$28,$A8, 2,$1E,$A8, 2,$18,$A6, 6,$14,$A3, 0
fx_trap:  .byte 2,$08,$8E, 3,$10,$88, 6,$40,$C6, 0
fx_gold:  .byte 4,$28,$AA, 4,$1E,$AA, 10,$17,$A8, 8,$17,$A4, 8,$17,$A2, 0
fx_win:   .byte 7,A4,$A9, 7,C5,$A9, 7,E5,$A9, 18,A4/2,$A9, 10,A4/2,$A4, 0
; the funeral dirge: the same descent as before, just stretched out (bigger frame counts,
; same byte count - the frames field is a free parameter) so it's still playing (voice 4,
; untouched by music_on/off or ov_load) as town_end() brings up the tombstone.
fx_die:   .byte 24,E4,$A8, 24,D3/2,$A7, 28,C3/2,$A6, 120,A3,$A4, 0
