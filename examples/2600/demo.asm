; Atari 2600 demo: colour bars, a playfield border and a sprite.
; Joystick moves the sprite, the fire button beeps.

        .setcpu "6502"

VSYNC  = $00
VBLANK = $01
WSYNC  = $02
COLUP0 = $06
COLUPF = $08
COLUBK = $09
CTRLPF = $0A
PF0    = $0D
PF1    = $0E
PF2    = $0F
RESP0  = $10
AUDC0  = $15
AUDF0  = $17
AUDV0  = $19
GRP0   = $1B
HMP0   = $20
HMOVE  = $2A
INPT4  = $0C
SWCHA  = $0280
INTIM  = $0284
TIM64T = $0296

        .segment "ZEROPAGE"
pos_x:  .res 1
pos_y:  .res 1
line:   .res 1

        .segment "CODE"
reset:  sei
        cld
        ldx #$FF
        txs
        inx                     ; clear TIA and RAM
        txa
@clear: sta $00,x
        inx
        bne @clear

        lda #76
        sta pos_x
        lda #90
        sta pos_y
        lda #1
        sta CTRLPF              ; mirrored playfield

frame:  lda #2                  ; 3 lines of vertical sync
        sta VSYNC
        sta WSYNC
        sta WSYNC
        sta WSYNC
        lda #0
        sta VSYNC

        lda #43                 ; 37 blank lines, timed by the RIOT
        sta TIM64T
        lda #2
        sta VBLANK

        lda SWCHA
        asl a                   ; bit 7: right
        bcs @left
        inc pos_x
@left:  asl a
        bcs @down
        dec pos_x
@down:  asl a
        bcs @up
        inc pos_y
@up:    asl a
        bcs @moved
        dec pos_y
@moved:
        lda #0
        ldx INPT4               ; fire is active low
        bmi @quiet
        lda #4
        sta AUDC0
        lda #12
        sta AUDF0
        lda #8
@quiet: sta AUDV0

        lda pos_x               ; coarse position by delay, fine by HMOVE
        sta WSYNC
        sec
@div:   sbc #15
        bcs @div
        eor #7
        asl a
        asl a
        asl a
        asl a
        sta HMP0
        sta RESP0
        sta WSYNC
        sta HMOVE

@wait:  lda INTIM
        bne @wait
        sta WSYNC
        sta VBLANK              ; A = 0: picture on

        lda #$0E
        sta COLUPF
        lda #$1E
        sta COLUP0

        ldx #0
picture:
        sta WSYNC
        txa
        and #$F0
        ora #$04
        sta COLUBK
        lda #$10                ; side walls
        ldy #0
        cpx #8
        bcc @solid
        cpx #184
        bcc @draw
@solid: lda #$F0
        ldy #$FF
@draw:  sta PF0
        sty PF1
        sty PF2

        txa                     ; 8-line sprite, two lines per row
        sec
        sbc pos_y
        lsr a
        cmp #8
        bcs @blank
        tay
        lda sprite,y
        bne @show
@blank: lda #0
@show:  sta GRP0

        inx
        cpx #192
        bne picture

        sta WSYNC
        lda #2                  ; 30 lines of overscan
        sta VBLANK
        lda #35
        sta TIM64T
@over:  lda INTIM
        bne @over
        sta WSYNC
        sta WSYNC
        jmp frame

        .segment "RODATA"
sprite: .byte $3C,$7E,$DB,$FF,$FF,$BD,$C3,$7E

        .segment "VECTORS"
        .word reset, reset, reset
