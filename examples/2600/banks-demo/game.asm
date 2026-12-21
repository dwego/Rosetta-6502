; A 32 KiB F4 cartridge to try the monitor's ROM tab with.
;
;   dasm game.asm -f3 -ogame.bin -lgame.lst
;   ../../../main --machine 2600 --bin game.bin --video --monitor
;
; Bank 7 draws the frame and calls bank 0 once per frame through a trampoline.
; Bank 1 holds tables full of $00 and $FF, bank 6 is reserved and banks 2 to 5
; are empty. DASM pads all of it, yet only a few hundred bytes are used.

    processor 6502

VSYNC   = $00
VBLANK  = $01
WSYNC   = $02
COLUBK  = $09

TO_BANK0 = $FFF4
TO_BANK7 = $FFFB

    seg.u variables
    org $80
color   ds 1
step    ds 1

; The same bytes at the same addresses in every bank: the program keeps
; running when a hotspot changes the bank under it.
    MAC TRAMPOLINES
    org BANK + $0FD0
    rorg $FFD0
CallLogic
    lda TO_BANK0
    jsr Logic
    lda TO_BANK7
    rts
Boot
    lda TO_BANK7
    jmp Reset
    rend
    org BANK + $0FFA
    rorg $FFFA
    .word Boot, Boot, Boot
    rend
    ENDM

Logic   = $F000         ; UpdateColor, in bank 0
Reset   = $F000         ; Start, in bank 7

; ---- bank 0: game logic ----
BANK    SET $0000
    seg bank0
    org BANK
    rorg $F000
UpdateColor subroutine
    inc step
    ldx step
    lda Palette,x
    sta color
    rts
    align 256
Palette
    ds 256,$0e
    rend
    TRAMPOLINES

; ---- bank 1: tables ----
BANK    SET $1000
    seg bank1
    org BANK
    rorg $F000
Sprite
    .byte $00,$ff,$00,$ff,$ff,$00,$ff,$00
    .byte $18,$3c,$7e,$ff,$ff,$7e,$3c,$18
Map
    ds 64,$00
    lda Map,x
    align 128
Music
    .byte $1f,$1f,$17,$00,$13,$00,$ff,$00
    rend
    TRAMPOLINES

; ---- banks 2 to 5: free for later ----
BANK    SET $2000
    seg bank2
    TRAMPOLINES
BANK    SET $3000
    seg bank3
    TRAMPOLINES
BANK    SET $4000
    seg bank4
    TRAMPOLINES
BANK    SET $5000
    seg bank5
    TRAMPOLINES

; ---- bank 6: set aside ----
BANK    SET $6000
    seg bank6
    org BANK
    rorg $F000
ReservedSaveArea
    ds 2048,$00
    rend
    TRAMPOLINES

; ---- bank 7: start up and kernel ----
BANK    SET $7000
    seg bank7
    org BANK
    rorg $F000
Start subroutine
    sei
    cld
    ldx #0
    txa
.clear
    dex
    txs
    pha
    bne .clear
.frame
    lda #2
    sta VSYNC
    sta WSYNC
    sta WSYNC
    sta WSYNC
    lda #0
    sta VSYNC
    jsr CallLogic
    lda color
    sta COLUBK
    ldx #0
.line
    sta WSYNC
    dex
    bne .line
    ldx #3
.rest
    sta WSYNC
    dex
    bne .rest
    jmp .frame
    rend
    TRAMPOLINES
