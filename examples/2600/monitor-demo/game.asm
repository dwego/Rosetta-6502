; Monitor demo: a rainbow that scrolls, and a white bar you move with the
; joystick. Small on purpose, so every page of the monitor has something to
; show. Self-contained: no include files.
;
;   dasm game.asm -f3 -ogame.bin -lgame.lst
;   dasm game.asm -f3 -ogame-overlap.bin -lgame-overlap.lst -DOVERLAP=1
;
; Two optional builds show what the monitor reports when something is wrong
; (see docs/monitor.md):
;   -DOVERLAP=1     declares one more variable on top of an existing one
;   -DOVERSCAN=33   a frame of 265 lines instead of 262
;   -DSLOWLINE=1    one picture line that takes more than 76 cycles

        processor 6502

; TIA write registers
VSYNC   = $00
VBLANK  = $01
WSYNC   = $02
COLUBK  = $09
GRP0    = $1B
; RIOT
SWCHA   = $0280
INTIM   = $0284
TIM64T  = $0296

        ifnconst OVERSCAN
OVERSCAN = 30
        endif

;-----------------------------------------------------------------------------
; RAM: a seg.u segment reserves bytes without emitting any.
;-----------------------------------------------------------------------------
        seg.u variables
        org $80
frame   ds 1            ; counts frames
bar_y   ds 1            ; line where the bar is drawn
color   ds 1            ; background colour for this frame
        ifconst OVERLAP
        org $81
blink   ds 1            ; same byte as bar_y: a mistake
        endif

;-----------------------------------------------------------------------------
; ROM
;-----------------------------------------------------------------------------
        seg code
        org $F000

start   sei
        cld
        ldx #0
        txa
clear   dex             ; the usual way to clear all RAM and the TIA:
        txs             ; the stack pointer walks down the whole page
        pha
        bne clear

        lda #96
        sta bar_y

main    jsr vertical_sync
        jsr game_logic
        jsr picture
        jsr overscan
        jmp main

;-----------------------------------------------------------------------------
vertical_sync
        lda #2
        sta VSYNC
        sta WSYNC
        sta WSYNC
        sta WSYNC
        lda #0
        sta VSYNC
        rts

;-----------------------------------------------------------------------------
; 37 lines of vertical blank: the game runs here, nothing is drawn.
;-----------------------------------------------------------------------------
game_logic
        lda #2
        sta VBLANK
        lda #44         ; the RIOT timer counts the 37 lines for us, in 64s
        sta TIM64T
        inc frame

        lda frame       ; pick this frame's colour from the table
        lsr
        lsr
        and #$0F
        tax
        lda palette,x
        sta color

        lda SWCHA       ; joystick: a pressed direction reads as 0
        and #$10
        bne not_up
        dec bar_y
not_up  lda SWCHA
        and #$20
        bne not_down
        inc bar_y
not_down

        jsr update_palette

vblank  lda INTIM       ; wait for the timer, however long the logic took
        bne vblank
        sta WSYNC
        rts

; main -> game_logic -> update_palette: two return addresses (4 bytes) and the
; byte saved here make the stack 5 bytes deep at this point.
update_palette
        pha
        ldx #10
spin    dex
        bne spin
        pla
        rts

;-----------------------------------------------------------------------------
; 192 lines of picture, one WSYNC per line.
;-----------------------------------------------------------------------------
picture lda #0
        sta VBLANK
        ldx #192
line    sta WSYNC
        txa
        clc
        adc frame
        sta COLUBK      ; a rainbow that scrolls
        lda #0
        cpx bar_y
        bne no_bar
        lda #$FF
no_bar  sta GRP0
        ifconst SLOWLINE
        cpx #100        ; one line does far too much work:
        bne fast        ; the beam passes WSYNC and the frame grows by a line
        ldy #14
slowly  dey
        bne slowly
fast
        endif
        dex
        bne line
        rts

;-----------------------------------------------------------------------------
overscan
        lda #2
        sta VBLANK
        ldx #OVERSCAN
over    sta WSYNC
        dex
        bne over
        rts

;-----------------------------------------------------------------------------
; Data in ROM: the monitor draws it green, apart from the code.
;-----------------------------------------------------------------------------
palette .byte $1E,$2E,$3E,$4E,$5E,$6E,$7E,$8E
        .byte $9E,$AE,$BE,$CE,$DE,$EE,$FE,$0E

        org $FFFC
        .word start     ; reset
        .word start     ; irq / brk
