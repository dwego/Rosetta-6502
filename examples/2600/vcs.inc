; Atari 2600 register names, for ca65.

; TIA, write
VSYNC  = $00
VBLANK = $01
WSYNC  = $02
RSYNC  = $03
NUSIZ0 = $04
NUSIZ1 = $05
COLUP0 = $06            ; player 0 and missile 0
COLUP1 = $07            ; player 1 and missile 1
COLUPF = $08            ; playfield and ball
COLUBK = $09            ; background
CTRLPF = $0A
REFP0  = $0B
REFP1  = $0C
PF0    = $0D
PF1    = $0E
PF2    = $0F
RESP0  = $10
RESP1  = $11
RESM0  = $12
RESM1  = $13
RESBL  = $14
AUDC0  = $15
AUDC1  = $16
AUDF0  = $17
AUDF1  = $18
AUDV0  = $19
AUDV1  = $1A
GRP0   = $1B
GRP1   = $1C
ENAM0  = $1D
ENAM1  = $1E
ENABL  = $1F
HMP0   = $20
HMP1   = $21
HMM0   = $22
HMM1   = $23
HMBL   = $24
VDELP0 = $25
VDELP1 = $26
VDELBL = $27
RESMP0 = $28
RESMP1 = $29
HMOVE  = $2A
HMCLR  = $2B
CXCLR  = $2C

; TIA, read
CXM0P  = $00
CXM1P  = $01
CXP0FB = $02
CXP1FB = $03
CXM0FB = $04
CXM1FB = $05
CXBLPF = $06
CXPPMM = $07
INPT0  = $08            ; paddle
INPT4  = $0C            ; fire, player 0 (bit 7 clear = pressed)
INPT5  = $0D            ; fire, player 1

; RIOT
SWCHA  = $0280          ; joysticks
SWCHB  = $0282          ; console switches
INTIM  = $0284
TIM1T  = $0294
TIM8T  = $0295
TIM64T = $0296
T1024T = $0297
