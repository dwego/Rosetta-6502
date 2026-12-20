; Starting point for an Atari 2600 game (NTSC, 4 KiB).
;   make atari                      this file
;   make atari GAME=my/game.asm     yours
;
; Shows a 48-pixel title, a player with one colour per row that the joystick
; moves, and beeps on fire.

        .setcpu "6502"
        .include "vcs.inc"

        .segment "ZEROPAGE"
pos_x:  .res 1
pos_y:  .res 1
row:    .res 1
temp:   .res 1
ptr:    .res 12                 ; six pointers into the title graphics

        .segment "CODE"
reset:  sei
        cld
        ldx #$FF
        txs
        inx                     ; X = 0: clear TIA and RAM
        txa
@clear: sta $00,x
        inx
        bne @clear

        lda #76
        sta pos_x
        lda #90
        sta pos_y

        ldx #10                 ; ptr[i] = title0 + 8 * i
        lda #<(title0 + 40)
@ptr:   sta ptr,x
        ldy #>title0
        sty ptr+1,x
        sec
        sbc #8
        dex
        dex
        bpl @ptr

; ---------------------------------------------------------------- frame
frame:  lda #2                  ; 3 lines of vertical sync
        sta VSYNC
        sta WSYNC
        sta WSYNC
        sta WSYNC
        lda #0
        sta VSYNC

        lda #43                 ; 37 lines of vertical blank
        sta TIM64T

        jsr game_logic

        ; title: two players, three close copies each, delayed graphics
        lda #3
        sta NUSIZ0
        sta NUSIZ1
        sta VDELP0
        sta VDELP1
        lda #$1E
        sta COLUP0
        sta COLUP1
        lda #$10
        sta HMP1
        lda #0
        sta HMP0

        sta WSYNC               ; player 0 at x=54, player 1 at x=62
        ldx #6
@delay: dex
        bne @delay
        nop
        bit $80
        sta RESP0
        sta RESP1
        sta WSYNC
        sta HMOVE

@wait:  lda INTIM
        bne @wait
        sta WSYNC
        sta VBLANK              ; A = 0: picture on

; ---------------------------------------------------------------- title
        ldy #7
title:  sty row
        lda (ptr),y
        sta GRP0
        sta WSYNC
        lda (ptr+2),y
        sta GRP1
        lda (ptr+4),y
        sta GRP0
        lda (ptr+6),y
        sta temp
        lda (ptr+8),y
        tax
        lda (ptr+10),y
        tay
        lda temp
        sta GRP1
        stx GRP0
        sty GRP1
        sta GRP0
        ldy row
        dey
        bpl title

        lda #0
        sta GRP0
        sta GRP1
        sta GRP0
        sta NUSIZ0
        sta NUSIZ1
        sta VDELP0
        sta VDELP1

        lda pos_x               ; player 0 is now the game sprite
        ldx #0
        jsr position
        sta WSYNC
        sta HMOVE

; ---------------------------------------------------------------- game area
        ldx #0
area:   sta WSYNC
        txa                     ; 8 rows of 2 lines
        sec
        sbc pos_y
        lsr a
        cmp #8
        bcs @blank
        tay
        lda colors,y
        sta COLUP0
        lda sprite,y
        jmp @show
@blank: lda #0
@show:  sta GRP0
        inx
        cpx #LINES
        bne area

        sta WSYNC
        lda #2                  ; 30 lines of overscan
        sta VBLANK
        lda #0
        sta GRP0
        lda #35
        sta TIM64T
@over:  lda INTIM
        bne @over
        sta WSYNC
        jmp frame

LINES = 182

; ---------------------------------------------------------------- logic
game_logic:
        lda SWCHA
        asl a                   ; bit 7: right (0 = pressed)
        bcs @left
        inc pos_x
@left:  asl a
        bcs @down
        dec pos_x
@down:  asl a
        bcs @up
        inc pos_y
@up:    asl a
        bcs @fire
        dec pos_y
@fire:  lda #0
        ldx INPT4
        bmi @quiet
        lda #4
        sta AUDC0
        lda #12
        sta AUDF0
        lda #8
@quiet: sta AUDV0
        rts

; Place object X (0 = P0, 1 = P1, ...) near column A. Follow with
; "sta WSYNC" and "sta HMOVE".
position:
        sta WSYNC
        sec
@div:   sbc #15
        bcs @div
        eor #7
        asl a
        asl a
        asl a
        asl a
        sta HMP0,x
        sta RESP0,x
        rts

        .segment "RODATA"
        .align 256              ; a page crossing would shift the title
title0: .byte $00,$11,$12,$14,$1E,$11,$11,$1E
title1: .byte $00,$39,$44,$44,$44,$45,$45,$38
title2: .byte $00,$E7,$14,$14,$E7,$04,$04,$F7
title3: .byte $00,$C4,$04,$04,$84,$04,$04,$DF
title4: .byte $00,$11,$11,$11,$11,$11,$11,$7C
title5: .byte $00,$10,$10,$F0,$10,$10,$10,$E0
sprite: .byte $3C,$7E,$DB,$FF,$FF,$BD,$C3,$7E
colors: .byte $44,$44,$36,$28,$1E,$1E,$C8,$C8

        .segment "VECTORS"
        .word reset, reset, reset
