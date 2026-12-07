; EPS-16 PLUS memory mod: 2 MB of RAM on J2 (OTIS bank 0, $400000-$5FFFFF) added to the 2 MB of
; bank 1, for 4 MB of sample memory. Goes in the free end of the boot ROM ($C1A000-); the ROM's
; memory manager entries jump here. Without the RAM on J2 everything runs as before.
;
; One heap from $400200 to the end of bank 1, with a fixed "wall" block across $600000 so that
; no block (instrument) ever spans the two banks: the ROM's routines are run on one side of the
; wall at a time (the heap's bounds $AF4/$AFC/$AE8 set to that side), and the free memory figures
; ($B00 total, $B04 largest, $B14 blocks) are then made for both sides.

BOUND1   = $600000      ; start of bank 1 (stock heap base)
MODBASE  = $400000      ; the mod's variables ($400000-$4001FF, outside the heap)
HEAP0    = $400200      ; heap start, bank 0
WALL     = $5FFE00      ; wall block: $5FFE00-$600200 (used, never moved)
WALLSIZE = $400
WALLEND  = $600200

V_WALLPTR = $400000     ; the wall's master pointer (holds WALL)
V_NEST    = $400004     ; byte: 1 while a ROM routine runs on one side
V_CAFC    = $400008     ; the heap's real end ($AFC) and $AE8, while a side is set
V_CAE8    = $40000C
V_SUM     = $400010
V_MAX     = $400014
V_D0      = $400018     ; (saving D0 around "pass")
V_IN      = $400040     ; registers on entry (15 longs)
V_OUT     = $400080     ; registers on return
V_CB      = $4000C0     ; combine's own save area
; (the tasks' stacks are small: the wrappers keep their registers here, not on the stack)

; ROM
R_INIT_2  = $c0930c     ; init, after its first two instructions
R_ROUND   = $c095e6
R_ALLOC_2 = $c09404     ; alloc, after "bsr round / cmp.l $b00.w,D1"
R_FREE_2  = $c0960a     ; free, after "cmpa.l #0,A0"
R_GROW_2  = $c09722     ; grow, after "movem.l ... / move.l $b00.w,D1"
R_UNDOCLR = $c098aa
R_DEL_CONT = $c0ac24    ; delete-instrument loop: next block / end of the loop
R_DEL_END  = $c0ac52

        .org $c1a000

; ---------------------------------------------------------------- the original routines
orig_init:
        jsr     R_UNDOCLR.l
        clr.l   $b0c.w
        jmp     R_INIT_2.l
orig_alloc:
        jsr     R_ROUND.l
        cmp.l   $b00.w, D1
        jmp     R_ALLOC_2.l
orig_free:
        cmpa.l  #0, A0
        jmp     R_FREE_2.l
orig_grow:
        movem.l D1-D2/D6-D7/A1/A4-A6, -(A7)
        move.l  $b00.w, D1
        jmp     R_GROW_2.l

; ---------------------------------------------------------------- sides of the wall
side0:  move.l  #HEAP0, $af4.w
        move.l  #WALL, $afc.w
        move.l  #WALL, $ae8.w
        rts
side1:  move.l  #WALLEND, $af4.w
        move.l  V_CAFC.l, $afc.w
        move.l  V_CAE8.l, $ae8.w
        rts
whole:  move.l  #HEAP0, $af4.w
        move.l  V_CAFC.l, $afc.w
        move.l  V_CAE8.l, $ae8.w
        rts
keep_end:                       ; the heap's real end, before a side is set
        move.l  $afc.w, V_CAFC.l
        move.l  $ae8.w, V_CAE8.l
        rts
; Z set when the mod is not in use here: inside an instrument's sub-heap, no RAM on J2 (stock
; base $600000), or already on one side
pass:   tst.b   $b16.w
        bne     pass_y
        cmpi.l  #BOUND1, $ae4.w
        beq     pass_y
        tst.b   V_NEST.l
        bne     pass_y
        moveq   #1, D0          ; (D0 is saved by the callers before this)
        rts
pass_y: moveq   #0, D0
        rts

; free memory of both sides into $B00 / $B04 / $B14 (all registers kept, D0 = 0)
combine:
        movem.l D1-D7/A0-A6, V_CB.l
        move.b  #1, V_NEST.l
        clr.l   V_SUM.l
        clr.l   V_MAX.l
        jsr     side0.l
        suba.l  A0, A0
        jsr     orig_free.l
        jsr     add_side.l
        jsr     side1.l
        suba.l  A0, A0
        jsr     orig_free.l
        jsr     add_side.l
        jsr     whole.l
        move.l  V_SUM.l, D1
        move.l  D1, $b00.w
        move.l  V_MAX.l, $b04.w
        lsr.l   #8, D1
        lsr.l   #1, D1
        move.w  D1, $b14.w
        move.b  #0, V_NEST.l
        movem.l V_CB.l, D1-D7/A0-A6
        moveq   #0, D0
        rts
add_side:
        move.l  V_SUM.l, D1
        add.l   $b00.w, D1
        move.l  D1, V_SUM.l
        move.l  $b04.w, D1
        cmp.l   V_MAX.l, D1
        bls     add_ok
        move.l  D1, V_MAX.l
add_ok: rts

; ---------------------------------------------------------------- init (ROM $C09304)
new_init:
        jsr     orig_init.l             ; (stock: heap = bank 1)
        movem.l D0-D2/A0-A1, -(A7)
        ; RAM on J2? each of its 4 rows (A19/A20), and not a flash chip
        lea     MODBASE.l, A0
        jsr     ramtest.l
        bne     init_no
        lea     $480000.l, A0
        jsr     ramtest.l
        bne     init_no
        lea     $500000.l, A0
        jsr     ramtest.l
        bne     init_no
        lea     $5ffff0.l, A0
        jsr     ramtest.l
        bne     init_no
        ; the heap: free $400200-WALL, wall, free WALLEND-end
        move.l  #MODBASE, $ae4.w
        move.l  #HEAP0, $af4.w
        move.l  $ae8.w, D0              ; (end of bank 1, as the stock init set it)
        move.l  D0, $afc.w
        move.l  #WALL, V_WALLPTR.l
        clr.b   V_NEST.l
        lea     HEAP0.l, A0
        move.l  #WALL-HEAP0+1, D1
        jsr     header.l
        lea     WALL.l, A0
        move.l  #WALLSIZE, D1
        jsr     header.l
        move.l  #V_WALLPTR, D1
        lsl.l   #4, D1
        swap    D1
        lsl.w   #4, D1
        move.l  D1, ($4,A0)
        lea     WALLEND.l, A0
        move.l  D0, D1
        sub.l   #WALLEND-1, D1
        jsr     header.l
        jsr     keep_end.l
        jsr     combine.l
        move.l  $b00.w, $aec.w
        move.l  $b04.w, $af0.w
init_no:
        movem.l (A7)+, D0-D2/A0-A1
        rts
header:                                 ; (A0) = block header for size D1 (+1 = free)
        lsl.l   #4, D1
        swap    D1
        lsl.w   #4, D1
        move.l  D1, (A0)
        rts
ramtest:                                ; Z set if A0..A0+7 holds what is written
        move.l  #$5550aaa8, (A0)
        move.l  #$a5a55a5a, ($4,A0)
        cmpi.l  #$5550aaa8, (A0)
        bne     rt_no
        cmpi.l  #$a5a55a5a, ($4,A0)
rt_no:  rts

; ---------------------------------------------------------------- free (ROM $C09604)
new_free:
        move.l  D0, V_D0.l
        jsr     pass.l
        movem.l V_D0.l, D0              ; (movem does not change the flags)
        beq     orig_free
        jsr     keep_end.l
        cmpa.l  #0, A0
        beq     combine                 ; free(0): count the free memory
        movem.l D0-D7/A0-A6, V_IN.l
        move.b  #1, V_NEST.l
        cmpa.l  #WALL, A0
        bcs     free_s0
        jsr     side1.l
        bra     free_go
free_s0: jsr    side0.l
free_go: jsr    orig_free.l
        jsr     whole.l
        move.b  #0, V_NEST.l
        movem.l V_IN.l, D0-D7/A0-A6
        bra     combine

; ---------------------------------------------------------------- alloc (ROM $C093FC)
new_alloc:
        move.l  D0, V_D0.l
        jsr     pass.l
        movem.l V_D0.l, D0              ; (movem does not change the flags)
        beq     orig_alloc
        movem.l D0-D7/A0-A6, V_IN.l     ; inputs
        jsr     keep_end.l
        move.b  #1, V_NEST.l
        move.l  D1, D5
        add.l   #$1ff, D5
        andi.l  #$fffffe00, D5
        ; the side with more free memory (a new sample, which takes all of its side's free
        ; memory, then gets the most; loads spread over both banks)
        jsr     side1.l
        suba.l  A0, A0
        jsr     orig_free.l
        move.l  $b00.w, D6              ; bank 1's free memory
        jsr     side0.l
        suba.l  A0, A0
        jsr     orig_free.l
        move.l  $b00.w, D7              ; bank 0's
        cmp.l   D6, D7
        bcc     al_try0                 ; (bank 0 has as much or more)
        jsr     side1.l
        cmp.l   D6, D5
        bls     al_go
        bra     al_full
al_try0:
        cmp.l   D7, D5                  ; (side 0 is set)
        bls     al_go
al_full:
        ; neither side has room: "memory full", as the stock alloc does
        jsr     whole.l
        move.b  #0, V_NEST.l
        jsr     combine.l
        movem.l V_IN.l, D0-D7/A0-A6
        move.b  #$38, D0
        trap    #0
al_go:  movem.l V_IN.l, D0-D7/A0-A6     ; (the inputs again)
        jsr     orig_alloc.l
        movem.l D0-D7/A0-A6, V_OUT.l    ; outputs
        jsr     whole.l
        move.b  #0, V_NEST.l
        jsr     combine.l
        movem.l V_OUT.l, D0-D7/A0-A6
        rts

; ---------------------------------------------------------------- grow (ROM $C0971A): block A3
new_grow:
        move.l  D0, V_D0.l
        jsr     pass.l
        movem.l V_D0.l, D0              ; (movem does not change the flags)
        beq     orig_grow
        movem.l D0-D7/A0-A6, V_IN.l
        jsr     keep_end.l
        move.b  #1, V_NEST.l
        cmpa.l  #WALL, A3
        bcs     gr_s0
        jsr     side1.l
        bra     gr_st
gr_s0:  jsr     side0.l
gr_st:  suba.l  A0, A0
        jsr     orig_free.l             ; (this side's free memory, which grow takes)
        movem.l V_IN.l, D0-D7/A0-A6
        jsr     orig_grow.l
        movem.l D0-D7/A0-A6, V_OUT.l
        jsr     whole.l
        move.b  #0, V_NEST.l
        jsr     combine.l
        movem.l V_OUT.l, D0-D7/A0-A6
        rts

; ---------------------------------------------------------------- delete instrument (ROM $C0AC1E)
; the loop that slides the following blocks down stops at the wall too
del_end:
        cmpa.l  $ae8.w, A0
        beq     del_stop
        cmpa.l  #WALL, A0
        beq     del_stop
        rts
del_stop:
        move.l  #R_DEL_END, (A7)
        rts
