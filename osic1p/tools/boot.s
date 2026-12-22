;=====================================================================
; BOOT.S -- track 0 of Weather's disk for the Challenger 1P
; (fujinet-rss-ticker's tools/osi/boot.s, after fujinet-fujiblast's).
; Taken from the card's own boot track (pico/osic1p/client/boot.s in
; fujinet-firmware), which loads one program from track 1 on. This one
; holds two, one for each screen layout (24x24 and 48x12), and loads the
; one CONFIG's layout setting names: it asks the card, and without an
; answer takes 24x24.
;
; The ROM's D loads it to $0E00, which a 4K C1P has, and jumps here; it
; reads the program through the 610 and runs it. Each track holds one
; OS-65D sector of up to 8 pages, so osiemu boots the same disk.
; mkdisk.py fills in the "FN65" block: for each layout the load address,
; entry, length in pages and the track the program starts on.
;=====================================================================

FLOPIN  = $C000                 ; PIA port A
FLOPOT  = $C002                 ; PIA port B
ACIA    = $C010
ACIADAT = $C011
KEYIN   = $FD00                 ; the ROM's key input: A = the key
PIPE_DATA   = $C200
PIPE_STATUS = $C201             ; read: STATUS, write: CONTROL
CTL_FLUSH   = $08
CTL_INFO    = $60               ; asks for the card's settings
CTL_RAM_ON  = $47               ; CONTROL: all three RAM blocks on
ST_AVAIL    = $80
PREF_48X12  = $01               ; in the settings' last byte
MSGLINE = $D205                 ; row 16, column 5

.segment "ZEROPAGE"
dest:   .res 2
left:   .res 1
count:  .res 1
msg:    .res 2
cursor: .res 1
skipn:  .res 1
wait:   .res 1

.segment "CODE"

start:  jmp boot

        .byte "FN65"
blocks: .word $1000, $1000      ; 24x24: where the program goes, its entry
        .byte 1, 1              ; its length in pages, the track it starts on
        .word $1000, $1000      ; 48x12
        .byte 1, 1
needs:  .byte 1                 ; 1: it needs the card's RAM at $2000

; The chosen layout's block, as it is used
loadat: .word 0
entry:  .word 0
pages:  .byte 0
first:  .byte 0

boot:   cld
        ldx #$FF
        txs
        lda #0
        sta cursor
        jsr getlayout           ; A = 0 for 24x24
        beq @pick
        lda #6                  ; the second block
@pick:  tax
        ldy #0
@copy:  lda blocks,x
        sta loadat,y
        inx
        iny
        cpy #6
        bne @copy
        lda needs
        beq load
        jsr ramchk
        lda loadat+1            ; below $2000 it's the 600 board's own
        cmp #$20
        bcs load
        sta msg+1
        lda #0
        sta msg
        tay
        lda #$55
        sta (msg),y
        cmp (msg),y
        beq load
        lda #<need8k
        ldy #>need8k
        jsr say
@stop:  jmp @stop
load:   lda #<loading
        ldy #>loading
        jsr say
        lda loadat
        sta dest
        lda loadat+1
        sta dest+1
        lda pages
        sta left
        lda #$7F                ; head down, stepping toward track 0
        sta FLOPOT
        ldx #32
        jsr delay

        ldx first               ; past the other program's tracks
        dex
        beq track
        stx skipn
@skip:  jsr step
        dec skipn
        bne @skip

track:  jsr step
@hole:  lda FLOPIN              ; the index, then its end
        bmi @hole
@after: lda FLOPIN
        bpl @after
        lda #$03
        sta ACIA
        lda #$58
        sta ACIA
@mark:  jsr getb                ; 43 57 track 58
        cmp #$43
        bne @mark
        jsr getb
        cmp #$57
        bne @mark
        jsr getb
        jsr getb
@sector: jsr getb               ; 76 number pages
        cmp #$76
        bne @sector
        jsr getb
        jsr getb
        sta count
        ldy #0
@page:  jsr getb
        sta (dest),y
        iny
        bne @page
        inc dest+1
        dec left
        beq done
        dec count
        bne @page
        lda #'.'
        jsr show
        jmp track

done:   lda #$FF                ; head up
        sta FLOPOT
        jmp (entry)

; Step the head in one track.
step:   lda #$7B                ; direction, then the pulse
        sta FLOPOT
        lda #$73
        sta FLOPOT
        lda #$7B
        sta FLOPOT
        ldx #10
        jmp delay

; The layout CONFIG saved, from the card's INFO: 'C' '1' and four settings,
; the last with PREF_48X12. A = nonzero for 48x12; 0 for 24x24 or when no
; card answers.
getlayout:
        lda #CTL_FLUSH
        sta PIPE_STATUS
        lda #CTL_INFO
        sta PIPE_STATUS
        ldx #0
@byte:  jsr infob
        bcs @none
        sta info,x
        inx
        cpx #6
        bne @byte
        lda info
        cmp #'C'
        bne @none
        lda info+1
        cmp #'1'
        bne @none
        lda info+5
        and #PREF_48X12
        rts
@none:  lda #0
        rts

; A byte of the answer, about half a second at most: carry set when none came.
infob:  lda #$A0
        sta wait
        ldy #0
@poll:  lda PIPE_STATUS
        and #ST_AVAIL
        bne @got
        dey
        bne @poll
        dec wait
        bne @poll
        sec
        rts
@got:   lda PIPE_DATA
        clc
        rts

info:   .res 6

getb:   lda ACIA
        lsr a
        bcc getb
        lda ACIADAT
        rts

; X times about 1.3 ms at 1 MHz.
delay:  ldy #$F8
@inner: dey
        bne @inner
        dex
        bne delay
        rts

; RAM at $2000, $4000 and $6000, or the card's turned on, or a stop.
ramchk: jsr ramthere
        bcc @good
        lda PIPE_STATUS
        and #$7E
        cmp #$2C
        bne @none
        lda #<askram
        ldy #>askram
        jsr say
@key:   jsr KEYIN
        and #$DF                ; either case
        cmp #'R'
        bne @key
        lda #CTL_RAM_ON
        sta PIPE_STATUS
        jsr ramthere
        bcc @good
@none:  lda #<noram
        ldy #>noram
        jsr say
@stop:  jmp @stop
@good:  rts

; Carry clear when each 8K block from $2000 holds what's written.
ramthere:
        ldx #$20
@block: stx msg+1
        lda #0
        sta msg
        ldy #0
        lda #$55
        sta (msg),y
        cmp (msg),y
        bne @gone
        lda #$AA
        sta (msg),y
        cmp (msg),y
        bne @gone
        txa
        clc
        adc #$20
        tax
        cpx #$80
        bne @block
        clc
        rts
@gone:  sec
        rts

; The 0-ended string at A/Y on the message line.
say:    sta msg
        sty msg+1
        ldy #0
        sty cursor
@next:  lda (msg),y
        beq @done
        jsr show
        ldy cursor
        jmp @next
@done:  rts

show:   ldy cursor
        sta MSGLINE,y
        inc cursor
        rts

loading: .byte "LOADING ", 0
askram:  .byte "R: CARD RAM ON  ", 0
noram:   .byte "NEEDS RAM AT $2000", 0
need8k:  .byte "NEEDS AN 8K C1P", 0
