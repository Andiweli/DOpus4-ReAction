; 68k sample
        section code,code
start:  movem.l d0-d2/a0,-(sp)
        move.l  #$10,d0         ; hex number
        lea     text(pc),a0
.loop   dbra    d0,.loop
        rts
text:   dc.b    "Hello",0
        even
