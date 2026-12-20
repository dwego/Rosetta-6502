; Coin catcher: a starting point for a game on Rosetta-6502.
; Arrows or WASD move. Catch the coins; the score is at the top.

        .setcpu "6502"

PAD        = $D002
RANDOM     = $D003
CTRL       = $D005
SOUND_LO   = $D006
SOUND_HI   = $D007
SOUND_CTRL = $D008
SPRITES    = $D200              ; y, tile, attributes, x
TILEMAP    = $D400              ; 32 x 30
COLORMAP   = $D800
CHARSET    = $C800              ; 8 bytes per tile

PLAYER     = SPRITES
COIN       = SPRITES + 4

TILE_PLAYER = 1
TILE_COIN   = 2
SPEED       = 2

        .segment "ZEROPAGE"
player_x:    .res 1
player_y:    .res 1
coin_x:      .res 1
coin_y:      .res 1
score:       .res 1             ; decimal (BCD)
beep:        .res 1             ; frames left
frame_ready: .res 1

        .segment "CODE"
reset:
        sei
        cld
        ldx #$FF
        txs

        ldx #15                 ; our two tiles
@gfx:   lda graphics,x
        sta CHARSET + TILE_PLAYER * 8,x
        dex
        bpl @gfx

        ldx #4                  ; "SCORE" on the top row
@label: lda label,x
        sta TILEMAP + 1,x
        dex
        bpl @label

        lda #120
        sta player_x
        sta player_y
        lda #0
        sta score
        sta beep
        sta frame_ready
        jsr place_coin
        jsr draw

        lda #$03                ; tile mode + vblank NMI
        sta CTRL

main:
        lda frame_ready         ; one update per frame
        beq main
        lda #0
        sta frame_ready

        jsr move_player
        jsr check_coin
        jsr update_sound
        jsr draw
        jmp main

move_player:
        lda PAD
        lsr a                   ; bit 0: up
        bcc @down
        ldx player_y
        cpx #8 + SPEED
        bcc @down
        dec player_y
        dec player_y
@down:  lsr a
        bcc @left
        ldx player_y
        cpx #232 - SPEED + 1
        bcs @left
        inc player_y
        inc player_y
@left:  lsr a
        bcc @right
        ldx player_x
        cpx #SPEED
        bcc @right
        dec player_x
        dec player_x
@right: lsr a
        bcc @done
        ldx player_x
        cpx #248 - SPEED + 1
        bcs @done
        inc player_x
        inc player_x
@done:  rts

check_coin:                     ; touching when both distances are < 8
        lda player_x
        sec
        sbc coin_x
        clc
        adc #7
        cmp #15
        bcs @no
        lda player_y
        sec
        sbc coin_y
        clc
        adc #7
        cmp #15
        bcs @no

        sed
        lda score
        clc
        adc #1
        sta score
        cld

        lda #<880
        sta SOUND_LO
        lda #>880
        sta SOUND_HI
        lda #1
        sta SOUND_CTRL
        lda #6
        sta beep
        jsr place_coin
@no:    rts

place_coin:
        lda RANDOM
        and #$7F
        clc
        adc #60
        sta coin_x
        lda RANDOM
        and #$7F
        clc
        adc #50
        sta coin_y
        rts

update_sound:
        lda beep
        beq @done
        dec beep
        bne @done
        lda #0
        sta SOUND_CTRL
@done:  rts

draw:
        lda player_y
        sta PLAYER + 0
        lda #TILE_PLAYER
        sta PLAYER + 1
        lda #$86                ; enabled, cyan
        sta PLAYER + 2
        lda player_x
        sta PLAYER + 3

        lda coin_y
        sta COIN + 0
        lda #TILE_COIN
        sta COIN + 1
        lda #$85                ; enabled, yellow
        sta COIN + 2
        lda coin_x
        sta COIN + 3

        lda score               ; two digits
        lsr a
        lsr a
        lsr a
        lsr a
        ora #'0'
        sta TILEMAP + 7
        lda score
        and #$0F
        ora #'0'
        sta TILEMAP + 8
        rts

nmi:
        pha
        lda #1
        sta frame_ready
        pla
        rti

irq:
        rti

        .segment "RODATA"
label:  .byte "SCORE"
graphics:
        .byte $3C,$7E,$DB,$FF,$FF,$BD,$C3,$7E   ; player
        .byte $3C,$66,$DB,$DB,$DB,$DB,$66,$3C   ; coin

        .segment "VECTORS"
        .word nmi, reset, irq
