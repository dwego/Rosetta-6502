        .setcpu "6502"

PRINTCHAR = $D000
KEYBOARD  = $D001
VRAM_BASE = $D100
EXIT_MMIO = $D0FF

        .segment "ZEROPAGE"
cur_x:  .res 1
cur_y:  .res 1
old_x:  .res 1
old_y:  .res 1
key:    .res 1
tmp:    .res 1

        .segment "CODE"

reset:
        sei
        cld
        ldx #$FF
        txs

        lda #8
        sta cur_x
        sta cur_y
        sta old_x
        sta old_y

        jsr print_banner
        jsr clear_vram
        jsr draw_border
        jsr draw_sprite

main_loop:
        lda KEYBOARD
        sta key

        ; se key == 0, pula leitura (sem BEQ)
        lda key
        bne got_key
        jsr delay
        jmp main_loop

got_key:
        ; eco no console
        lda key
        jsr putc

        ; Q/q sai
        lda key
        cmp #'q'
        bne @chkQ2
        jmp do_exit
@chkQ2:
        lda key
        cmp #'Q'
        bne @move
        jmp do_exit

@move:
        ; WASD
        lda key
        cmp #'w'
        bne @chkW2
        jsr move_up
        jmp main_loop
@chkW2:
        lda key
        cmp #'W'
        bne @chkS
        jsr move_up
        jmp main_loop

@chkS:
        lda key
        cmp #'s'
        bne @chkS2
        jsr move_down
        jmp main_loop
@chkS2:
        lda key
        cmp #'S'
        bne @chkA
        jsr move_down
        jmp main_loop

@chkA:
        lda key
        cmp #'a'
        bne @chkA2
        jsr move_left
        jmp main_loop
@chkA2:
        lda key
        cmp #'A'
        bne @chkD
        jsr move_left
        jmp main_loop

@chkD:
        lda key
        cmp #'d'
        bne @chkD2
        jsr move_right
        jmp main_loop
@chkD2:
        lda key
        cmp #'D'
        bne @donekey
        jsr move_right

@donekey:
        jmp main_loop

do_exit:
        lda #$01
        sta EXIT_MMIO
hang:
        jmp hang

; -------------------------
; IO
; -------------------------
putc:
        sta PRINTCHAR
        rts

print_banner:
        lda #'O'
        jsr putc
        lda #'K'
        jsr putc
        lda #10
        jsr putc
        rts

; -------------------------
; VRAM helpers (16x16)
; offset = (y<<4)+x
; -------------------------
calc_offset_cur:
        lda cur_y
        asl a
        asl a
        asl a
        asl a
        clc
        adc cur_x
        rts

calc_offset_old:
        lda old_y
        asl a
        asl a
        asl a
        asl a
        clc
        adc old_x
        rts

clear_vram:
        ldx #$00
@clr:
        lda #'.'
        sta VRAM_BASE, x
        inx
        bne @clr
        rts

draw_border:
        ; top row y=0: x=0..15 '#'
        ldx #$00
@top:
        lda #'#'
        sta VRAM_BASE, x
        inx
        cpx #$10
        bne @top

        ; bottom row y=15: base offset = 15*16 = $F0
        ldx #$00
@bot:
        lda #'#'
        sta VRAM_BASE+$F0, x
        inx
        cpx #$10
        bne @bot

        ; left/right columns for y=1..14
        ldy #$01
@cols:
        ; left: offset = y*16 + 0
        tya
        asl a
        asl a
        asl a
        asl a
        tax
        lda #'#'
        sta VRAM_BASE, x

        ; right: offset = y*16 + 15
        txa
        clc
        adc #$0F
        tax
        lda #'#'
        sta VRAM_BASE, x

        iny
        cpy #$0F
        bne @cols
        rts

draw_sprite:
        lda cur_x
        sta old_x
        lda cur_y
        sta old_y

        jsr calc_offset_cur
        tax
        lda #'@'
        sta VRAM_BASE, x
        rts

erase_sprite:
        jsr calc_offset_old
        tax
        lda #'.'
        sta VRAM_BASE, x
        rts

; -------------------------
; Movement (clamped inside border 1..14)
; -------------------------
move_up:
        lda cur_y
        cmp #$01
        bne @ok
        rts
@ok:
        jsr erase_sprite
        dec cur_y
        jsr draw_sprite
        rts

move_down:
        lda cur_y
        cmp #$0E
        bne @ok
        rts
@ok:
        jsr erase_sprite
        inc cur_y
        jsr draw_sprite
        rts

move_left:
        lda cur_x
        cmp #$01
        bne @ok
        rts
@ok:
        jsr erase_sprite
        dec cur_x
        jsr draw_sprite
        rts

move_right:
        lda cur_x
        cmp #$0E
        bne @ok
        rts
@ok:
        jsr erase_sprite
        inc cur_x
        jsr draw_sprite
        rts

delay:
        ldy #$10
@d1:    ldx #$FF
@d2:    dex
        bne @d2
        dey
        bne @d1
        rts

nmi:
        rti
irq:
        rti

        .segment "VECTORS"
        .word nmi
        .word reset
        .word irq
