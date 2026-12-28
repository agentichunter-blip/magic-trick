; Atari 5200 test cartridge for the Atari core simulation (8 KB, $A000-$BFFF).
; The BIOS shows its title screen with the name below, then starts the code:
; background colour bars from VCOUNT, moving each frame; the top fire button
; reverses them.
COLBK  = $C01A
TRIG0  = $C010
DMACTL = $D400
WSYNC  = $D40A
VCOUNT = $D40B
NMIEN  = $D40E
frame  = $80
dir    = $81
last   = $82
.segment "CODE"
start:  sei
        lda #0
        sta NMIEN
        sta DMACTL
        sta frame
        lda #1
        sta dir
loop:   lda VCOUNT
        cmp last
        sta last
        bcs same
        lda TRIG0
        beq back
        lda #1
        bne setd
back:   lda #$ff
setd:   sta dir
        lda frame
        clc
        adc dir
        sta frame
same:   lda VCOUNT
        clc
        adc frame
        sta WSYNC
        sta COLBK
        jmp loop
.segment "HEADER"
        ; title: 20 ANTIC internal codes, then the year (two digits)
        .byte $00,$00,$2D,$21,$27,$29,$23,$00,$34,$32,$29,$23,$2B,$00,$34,$25,$33,$34,$00,$00
        .byte $12,$16
        .word start
