; Delve! Atari: floating combat damage/heal numbers via Player/Missile graphics (hardware
; sprites), so they can show in red/green independent of the portraits' single-hue GTIA 9
; picture. Double-line-resolution PM data lives at $B800-$BBFF, just above the dungeon
; screen's own graphics data (which ends around $B40F) and below the C stack's new ceiling.
; delve.cfg's __RESERVED_MEMORY__ moves c_sp down from MEMTOP ($BC1F) to $B7FF — just enough
; that the stack's range ($B7FF and below) and this 1K PM block ($B800 and up) never overlap,
; while still leaving ~1000 bytes of stack headroom above the graphics data below it. MEMTOP
; sits right below the OS's own default screen memory, so free space must come from below
; c_sp, not from trimming __STACKSIZE__ — that symbol only feeds system_check.o's RAM check,
; not crt0's actual stack placement for this target.
;
; pmg_init (called once from main(), before any screen is shown): zeroes the player data,
; points PMBASE at $BC00, enables players (GRACTL), and folds the player-DMA bit into
; gfx.c's SDMCTL shadow (the real DMACTL, like GPRIOR/SDLSTL/CHBAS, is reloaded from its
; shadow by this game's own immediate VBI every frame — see sound.s's ivbi — so anything
; set only in the hardware register would be undone within a frame).
;
; void __fastcall__ gfx_fxnum(unsigned char x, int n): x is the panel's left byte column
; within a dungeon-screen scanline (combat.c's FX_HERO=2 or FX_ENC=22), n is the signed
; amount to show (negative = damage, red; positive = heal, green). Clamped to +-9: two
; players (sign, digit — the resident memory this must fit in has no room for a tens digit
; too), each traced straight from the OS ROM font (same font and character-code mapping
; gfx.c's ds_log() already uses, so no new glyph data is needed), held briefly, then hidden
; (the colour itself goes through PCOLR0-1, the OS shadow for COLPM0-1, for the same reason
; DMACTL above needs the SDMCTL shadow).

        .export _gfx_fxnum, _pmg_init
        .import popa

PMBASE  = $D407
GRACTL  = $D01D
HPOSP0  = $D000
SDMCTL  = $022F            ; shadow; the real DMACTL ($D400) is reloaded from this every frame
PCOLR0  = $02C0            ; shadow for COLPM0-2; real hardware reloaded from this every frame
RTCLOK  = $14
FONT    = $E000

PM_BASE = $B800            ; PMBASE register value $B8: double-line res, 1K @ $B800-$BBFF
P0      = PM_BASE + $200   ; $BA00
P1      = PM_BASE + $280   ; $BA80
P2      = PM_BASE + $300   ; $BB00

; Second visual pass: the hero number showed, low and left of centre; the encounter number
; never showed at all, because it was placed past HPOS 208 — off the visible 160-color-clock
; playfield entirely (a GTIA9 byte is 4 color clocks, not 8 as first assumed: ANTIC mode F's
; 8 hires pixels/byte at 2 pixels/clock is 4 clocks/byte, not 8). Panels are bytes 2-17 (hero)
; and 22-37 (encounter), 16 bytes = 64 clocks wide each; HPOSP = 48 + 4*byte_column gives each
; panel's left edge, and a 16-clock-wide (sign+digit) number centers 24 clocks in from there.
GLYPH_ROW = 45             ; buffer row the glyph's top line starts at (tune in the emulator)
HPOS_HERO = 80             ; HPOSP0 for a number over the hero panel      (tune in the emulator)
HPOS_ENC  = 160            ; HPOSP0 for a number over the encounter panel (tune in the emulator)
CHAR_W    = 8              ; HPOSP spacing between the 2 characters

        .segment "ZEROPAGE"
fptr:   .res 2
dst:    .res 2

        .segment "LOWBSS"
val:    .res 2
neg:    .res 1
col:    .res 1

        .segment "LOWCODE"

; void pmg_init(void)
_pmg_init:
        lda #0
        ldx #127
@z:     sta P0,x
        sta P1,x
        sta P2,x
        dex
        bpl @z
        lda #$B8
        sta PMBASE
        lda #$02            ; GRACTL: players on (missiles stay off)
        sta GRACTL
        lda SDMCTL
        ora #$08             ; DMACTL: player DMA (resolution bit 0x10 stays clear: double-line)
        sta SDMCTL
        rts

; waits A frames (A>0)
wait:   tax
@f:     lda RTCLOK
@s:     cmp RTCLOK
        beq @s
        dex
        bne @f
        rts

; draws screen-font code A into the 8 bytes at dst (zero page); font rows copied verbatim
draw_glyph:
        asl a
        asl a
        asl a
        sta fptr
        lda #>FONT
        sta fptr+1
        ldy #0
@cp:    lda (fptr),y
        sta (dst),y
        iny
        cpy #8
        bne @cp
        rts

; void __fastcall__ gfx_fxnum(unsigned char x, int n)
_gfx_fxnum:
        sta val
        stx val+1
        jsr popa
        sta col
        lda #0
        sta neg
        lda val+1
        bpl @pos
        sec                  ; negative: val = 0 - val
        lda #0
        sbc val
        sta val
        lda #0
        sbc val+1
        sta val+1
        lda #1
        sta neg
@pos:
        lda val+1             ; clamp to 0-9 (the resident budget has room for one digit)
        bne @clamp
        lda val
        cmp #10
        bcc @okrange
@clamp: lda #9
        sta val
@okrange:

        lda #<(P0+GLYPH_ROW)   ; sign glyph -> P0
        sta dst
        lda #>(P0+GLYPH_ROW)
        sta dst+1
        lda neg
        bne @mns
        lda #11                ; '+'
        jmp @sdraw
@mns:   lda #13                ; '-'
@sdraw: jsr draw_glyph

        lda val                ; digit glyph -> P1
        clc
        adc #16
        sta fptr
        lda #<(P1+GLYPH_ROW)
        sta dst
        lda #>(P1+GLYPH_ROW)
        sta dst+1
        lda fptr
        jsr draw_glyph

        lda col                ; position: hero panel or encounter panel
        cmp #12
        bcc @hero
        lda #HPOS_ENC
        jmp @hset
@hero:  lda #HPOS_HERO
@hset:  sta HPOSP0
        clc
        adc #CHAR_W
        sta HPOSP0+1

        lda neg                ; colour: red for damage, green for heal, full luminance
        bne @red
        lda #$C0|14
        jmp @colset
@red:   lda #$40|14
@colset: sta PCOLR0
        sta PCOLR0+1

        lda #24                ; a brief hold, then hide (no step-fade: no room for it)
        jsr wait

        ldy #7
        lda #0
@clr:   sta P0+GLYPH_ROW,y
        sta P1+GLYPH_ROW,y
        dey
        bpl @clr
        rts
