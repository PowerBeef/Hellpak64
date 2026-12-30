# SPDX-License-Identifier: GPL-2.0-or-later
# Walls, grates and the sky on the RSP. The CPU sends a sheet for each wall, which
# tells where the wall is and how bright, and then the ranges of it that show, with
# their pages of texture. This program loads the pages, finds the edges and writes
# the RDP triangles, at most two for a page. See fdwall_layout.h.
# fdwall_model.inc does the same in C, equal to the last bit, for the tests.
#include <rsp_queue.inc>
#include "fdwall_layout.h"

    .set noreorder
    .set at

    .data
    RSPQ_BeginOverlayHeader
        RSPQ_DefineCommand Walls_Draw, 16
        RSPQ_DefineCommand Walls_Places, 12
        RSPQ_DefineCommand Walls_Copy, 8
    RSPQ_EndOverlayHeader

    # To find the first whole line of an edge, for the columns at both ends
    # and for the ends themselves. First the upper edge, then the lower one, whose
    # last line at a pair counts too.
    .align 4
ROUND_PART:  .half 0xffff,0xffff,0xffff,0xffff, 0,0,0xffff,0xffff
ROUND_WHOLE: .half 0,0,0,0, 1,1,0,0
    # An edge that may cover more does so by 1/64 of a line. By the two exact flags.
MORE:
    .half 0,0,-1024,-1024, 0,0,1024,1024
    .half 0,0,0,0,         0,0,1024,1024
    .half 0,0,-1024,-1024, 0,0,1,1
    .half 0,0,0,0,         0,0,1,1
    # The light is not scaled with a power of two like the rest.
SCALED: .half -1,-1,-1,0, -1,-1,-1,0
STILL:  .half 0,0,0,1, 0,0,0,1

    RSPQ_BeginSavedState
DATA_AT:    .long 0         # the first page in memory
LUTS_AT:    .long 0         # the first palette
SHOWN:      .long 0         # what texture memory holds: page << 8 | palette
COPY_AT:    .long 0         # for the check: where the commands go instead
    RSPQ_EndSavedState

    .bss
    .align 4
#define RECORDS_BYTES 640
PARTS:      .ds.b 2*PART_BYTES      # of the current sheet
LEVEL:      .ds.b 1                 # the size of its texture
POWER:      .ds.b 1
LIGHT:      .ds.b 1
BACK:       .ds.b 1
FIRST:      .ds.b 4                 # its first pixel
WIDTH:      .ds.b 4                 # texels in a page, times 32 * 2
LAST:       .ds.b 4                 # end of the pages of a range
EDGES:      .ds.b 16                # of the current range
BASE:       .ds.b 32                # s t w and tone with their steps, for the page
RECORDS:    .ds.b RECORDS_BYTES
MASK:       .ds.b 4                 # see below
    # A piece takes up to two triangles and 48 bytes to load a page and a palette.
#define TRIANGLE 160
#define PIECE_BYTES (2*TRIANGLE+48)
#define ROOM (5*PIECE_BYTES)
#define SOURCE  RSPQ_SCRATCH_MEM+8
    .align 4
COMMANDS:   .ds.b ROOM+16

    .text
    #define rec     s1
    #define recs    s2      // end of the records in DMEM
    #define out     s3
    #define pagep   s5
    #define from    s6      // pixels of the view
    #define to      s7
    #define origin  fp
    #define stop    v0      // first pixel behind the page
    #define flags   v1
    #define op      k0      // first word of a triangle
    #define bytes   k1      // of the records still to come
    #define left    t8
    #define top     t9
    #define center  a3
    #define mask    t6      // to the first pixel of a column: ~1 for pairs, ~0 for one
    #define reach   t6      // a pixel less for pairs, times 8. Only until the edges are known

    #define vbase_i $v01    // s t w light and their steps
    #define vbase_f $v02
    #define vstep_i $v03    // the steps, then nothing
    #define vstep_f $v04
    #define vedges  $v05
    #define vsixteen     $v06
    #define vone    $v07
    #define vround_f $v08
    #define vround_i $v09
    #define vmore   $v10
    #define voff    $v11    // eight times the distance from the origin
    #define vline_i $v12
    #define vline_f $v13
    #define vrow    $v14
    #define vofs    $v15    // to the left end, to the right end, lines, power of two
    #define vleft_i $v16
    #define vleft_f $v17
    #define vright_i $v18
    #define vright_f $v19
    #define vdown_i $v20
    #define vdown_f $v21
    #define vac_i   $v22    // pixels for each line
    #define vac_f   $v23
    #define vx_i    $v24    // where the edges cross their first whole line
    #define vx_f    $v25
    #define vtmp    $v26
    #define va      $v27
    #define vb      $v28
    #define vc      $v29

    #############################################################
    # Walls_Places: where the pages and the palettes are
    #############################################################
    .func Walls_Places
Walls_Places:
    sw a1, %lo(DATA_AT)
    j RSPQ_Loop
    sw a2, %lo(LUTS_AT)
    .endfunc
    .func Walls_Copy
Walls_Copy:
    j RSPQ_Loop
    sw a1, %lo(COPY_AT)
    .endfunc

    #############################################################
    # Walls_Draw
    # a0: 1 << 17 if a column is a single pixel wide, not two
    #     | 1 << 16 if texture memory holds anything else | bytes of records
    # a1: records in memory
    # a2: left edge of the view << 16 | first line
    # a3: line at the height of the eye
    #############################################################
    .func Walls_Draw
Walls_Draw:
    srl mask, a0, 17
    andi mask, 1
    addi mask, -2
    sw mask, %lo(MASK)
    srl t0, a0, 16
    andi t0, 1
    beqz t0, 1f
    andi bytes, a0, 0xffff
    li t0, -1
    sw t0, %lo(SHOWN)
1:  sw a1, %lo(SOURCE)
    srl left, a2, 16
    andi top, a2, 0xffff
    vor vsixteen, vzero, K16
    vor vone, vzero, K1
    li t0, %lo(ROUND_PART)
    lqv vround_f, 0x00,t0
    lqv vround_i, 0x10,t0
    vxor vstep_i, vzero, vzero
    vxor vstep_f, vzero, vzero
    vxor vdown_i, vzero, vzero
    vxor vdown_f, vzero, vzero
    li out, %lo(COMMANDS)

    # Load as many records as fit. The last of them may be cut off.
Records_Load:
    lw s0, %lo(SOURCE)
    li s4, %lo(RECORDS)
    li t0, RECORDS_BYTES
    ble bytes, t0, 1f
    add recs, s4, bytes
    b 2f
    addi recs, s4, RECORDS_BYTES-WALL_MOST_BYTES+1
1:  move t0, bytes
2:  jal DMAIn
    addi t0, -1
    li rec, %lo(RECORDS)

Record:
    lh t0, RANGE_FROM(rec)
    bltz t0, Range
    lw t1, SHEET_LEVEL(rec)

    # A new sheet: spread it over the two parts. S is w times the texel at the
    # height of the eye, divided by 1,024.
    lhu t2, SHEET_X(rec)
    sw t1, %lo(LEVEL)
    sw t2, %lo(FIRST)
    li t0, %lo(PARTS)
    lsv vbase_i.e1, SHEET_T,rec
    lsv vbase_f.e1, SHEET_T+2,rec
    lsv vbase_i.e2, SHEET_W,rec
    lsv vbase_f.e2, SHEET_W+2,rec
    lsv vbase_i.e3, SHEET_TONE,rec
    lsv vbase_f.e3, SHEET_TONE+2,rec
    lsv vbase_i.e5, SHEET_STEPS+4,rec
    lsv vbase_f.e5, SHEET_STEPS+6,rec
    lsv vbase_i.e6, SHEET_STEPS+0,rec
    lsv vbase_f.e6, SHEET_STEPS+2,rec
    lsv vbase_i.e7, SHEET_STEPS+8,rec
    lsv vbase_f.e7, SHEET_STEPS+10,rec
    lsv va.e0, SHEET_MIDS,rec
    lsv vb.e0, SHEET_MIDS+2,rec
    lsv va.e1, SHEET_MIDS+4,rec
    lsv vb.e1, SHEET_MIDS+6,rec
    lsv va.e4, SHEET_MIDS,rec
    lsv vb.e4, SHEET_MIDS+2,rec
    lsv va.e5, SHEET_MIDS+4,rec
    lsv vb.e5, SHEET_MIDS+6,rec
    lqv vtmp, SHEET_EDGES,rec
    lqv vc, SHEET_EDGES+16,rec
    sqv vtmp, PART_EDGES,t0
    sqv vc, PART_BYTES+PART_EDGES,t0
    vmudl vtmp, vb, vbase_f.h2
    vmadm vtmp, va, vbase_f.h2
    vmadn vtmp, vb, vbase_i.h2
    vmadh vtmp, va, vbase_i.h2
    vsar va, COP2_ACC_HI
    vsar vb, COP2_ACC_MD
    vsar vc, COP2_ACC_LO
    vmudl vtmp, vc, K64
    vmadn vtmp, vb, K64
    vmadh va, va, K64
    vmadn vb, vzero, vzero
    sqv vbase_i, PART_WHOLE,t0
    sqv vbase_f, PART_FRACTION,t0
    sqv vbase_i, PART_BYTES+PART_WHOLE,t0
    sqv vbase_f, PART_BYTES+PART_FRACTION,t0
    ssv va.e0, PART_WHOLE,t0
    ssv vb.e0, PART_FRACTION,t0
    ssv va.e4, PART_WHOLE+8,t0
    ssv vb.e4, PART_FRACTION+8,t0
    ssv va.e1, PART_BYTES+PART_WHOLE,t0
    ssv vb.e1, PART_BYTES+PART_FRACTION,t0
    ssv va.e5, PART_BYTES+PART_WHOLE+8,t0
    ssv vb.e5, PART_BYTES+PART_FRACTION+8,t0
    b Record_Next
    addi t1, rec, SHEET_BYTES

Range:
    lbu flags, RANGE_FLAGS(rec)
    andi from, t0, 511
    srl t2, t0, 12
    andi t2, 7                  # pages - 1
    sll t2, 1
    addi pagep, rec, RANGE_PAGES
    addi t2, 2
    add t2, pagep
    sw t2, %lo(LAST)
    lw origin, %lo(FIRST)
    andi t2, flags, WALL_LOWER
    beqz t2, 1f
    li t0, %lo(PARTS)
    addi t0, PART_BYTES
1:  lqv vbase_i, PART_WHOLE,t0
    lqv vbase_f, PART_FRACTION,t0
    lqv vedges, PART_EDGES,t0
    # An edge that nearer things cut off is a line of the view.
    andi t3, flags, WALL_CUT_TOP|WALL_CUT_BOTTOM
    li t4, %lo(EDGES)
    beqz t3, 2f
    sqv vedges, 0x00,t4
    andi t3, flags, WALL_CUT_TOP
    beqz t3, 1f
    lbu t3, RANGE_ABOVE(rec)
    sll t3, 12
    sw t3, 0x00(t4)
    sw zero, 0x04(t4)
1:  andi t3, flags, WALL_CUT_BOTTOM
    beqz t3, 1f
    lbu t3, RANGE_BELOW(rec)
    sll t3, 12
    sw t3, 0x08(t4)
    sw zero, 0x0c(t4)
1:  lqv vedges, 0x00,t4
2:  lbu t5, %lo(LEVEL)
    beqz t5, 1f
    lui op, 0x0e00
    addi t0, t5, 2
    sll t0, 16
    or op, t0
1:  sll t5, 1
    li t0, 1<<10
    sllv t0, t0, t5
    sw t0, %lo(WIDTH)
    lbu t1, RANGE_FIRST(rec)
    beqz t1, 1f
    addi t5, 10
    jal Turn
    sllv t0, t1, t5
    b Page
    nop
1:  jal Steps
    nop
Page:
    # Room for one more piece?
    li t0, %lo(COMMANDS+ROOM-PIECE_BYTES)
    ble out, t0, 1f
    lhu t1, 0(pagep)
    jal Send
    nop
    lhu t1, 0(pagep)
1:  addi pagep, 2
    andi stop, t1, 511
    lbu t2, %lo(LIGHT)
    srl t1, 9
    sll t0, t1, 8
    or t0, t2
    lw t3, %lo(SHOWN)
    beq t0, t3, Piece
    move to, stop

    # Another page or palette
    sw t0, %lo(SHOWN)
    lui t4, 0xe700              # SYNC_PIPE
    sw t4, 0x00(out)
    sw zero, 0x04(out)
    lui t4, 0xe600              # SYNC_LOAD
    sw t4, 0x08(out)
    sw zero, 0x0c(out)
    addi out, 0x10
    sra t4, t3, 8
    beq t4, t1, 1f
    lbu t5, %lo(LEVEL)
    li t4, 0xfd100000|63        # SET_TEXTURE_IMAGE
    sw t4, 0x00(out)
    lw t4, %lo(DATA_AT)
    sll t1, 11
    add t1, t4
    sw t1, 0x04(out)
    lui t4, 0xf300              # LOAD_BLOCK
    sw t4, 0x08(out)
    li t4, 128
    sllv t4, t4, t5
    li t5, 1<<24|1023<<12
    or t4, t5
    sw t4, 0x0c(out)
    addi out, 0x10
1:  andi t4, t3, 0xff
    bltz t3, 2f
    nop
    beq t4, t2, Piece
    nop
2:  li t4, 0xfd100000|255
    sw t4, 0x00(out)
    lw t4, %lo(LUTS_AT)
    sll t2, 9
    add t2, t4
    sw t2, 0x04(out)
    lui t4, 0xf000              # LOAD_TLUT
    sw t4, 0x08(out)
    li t4, 2<<24|255<<14
    sw t4, 0x0c(out)
    addi out, 0x10

    #############################################################
    # Pixels from to to-1 of the page
    #############################################################
Piece:
    sub t4, from, origin
    sub t5, to, origin
    mtc2 t4, vofs.e0
    mtc2 t5, vofs.e1
    # The first pixels of the columns at both ends
    lw mask, %lo(MASK)
    addi t1, t5, -1
    and t0, t4, mask
    and t1, mask
    addi reach, mask, 1
    sll reach, 3
    sll t0, 3
    sll t1, 3
    sll t4, 3
    sll t5, 3
    mtc2 t0, voff.e0
    mtc2 t0, voff.e4
    mtc2 t1, voff.e1
    mtc2 t1, voff.e5
    # A pair has the lines of its first pixel, so there an edge that may cover more
    # reaches a pixel further.
    andi t0, flags, WALL_EXACT_TOP
    lw t1, %lo(EDGES)+4
    move t2, t4
    bnez t0, 1f
    move t3, t5
    blez t1, 1f
    nop
    add t2, reach
    add t3, reach
1:  mtc2 t2, voff.e2
    mtc2 t3, voff.e3
    andi t0, flags, WALL_EXACT_BOTTOM
    lw t1, %lo(EDGES)+12
    bnez t0, 1f
    andi t2, flags, WALL_EXACT_TOP|WALL_EXACT_BOTTOM
    bgez t1, 1f
    nop
    add t4, reach
    add t5, reach
1:  mtc2 t4, voff.e6
    mtc2 t5, voff.e7
    sll t2, 4
    addi t2, %lo(MORE)
    lqv vmore, 0x00,t2
    # Lines of the edges, 16.16
    vmudm vtmp, vsixteen, vedges.h1
    vmadh vtmp, vsixteen, vedges.h0
    vmadm vtmp, voff, vedges.h3
    vmadn vtmp, vone, vmore
    vmadh vline_i, voff, vedges.h2
    vmadn vline_f, vzero, vzero
    vaddc vtmp, vline_f, vround_f
    vadd vrow, vline_i, vround_i
    # Place in the texture and w at both ends
    vmudn vtmp, vbase_f, K1
    vmadh vtmp, vbase_i, K1
    vmadn vtmp, vstep_f, vofs.e0
    vmadh vleft_i, vstep_i, vofs.e0
    vmadn vleft_f, vzero, vzero
    vmudn vtmp, vbase_f, K1
    vmadh vtmp, vbase_i, K1
    vmadn vtmp, vstep_f, vofs.e1
    vmadh vright_i, vstep_i, vofs.e1
    vmadn vright_f, vzero, vzero

    # Where does the upper edge begin? A level one is enough if both ends differ by
    # less than two lines or if there is room above.
    #define t_left  a0
    #define t_right a1
    #define b_left  a2
    #define b_right s4
    andi t0, flags, WALL_EXACT_TOP
    mfc2 t_left, vrow.e0
    bnez t0, Top_Slopes
    mfc2 t_right, vrow.e1
    sub t1, t_left, t_right
    bltz t1, 1f                 # the higher one goes to t0
    move t0, t_left
    move t0, t_right
1:  addi t1, 1
    sltiu t1, t1, 3             # -1, 0 or 1
    bnez t1, Top_Level
    lbu t2, RANGE_HIGHEST(rec)
    blt t0, t2, Top_Slopes
    nop
Top_Level:
    move t_left, t0
    b Bottom
    move t_right, t0
Top_Slopes:
    mfc2 t_left, vrow.e2
    mfc2 t_right, vrow.e3
Bottom:
    andi t0, flags, WALL_EXACT_BOTTOM
    mfc2 b_left, vrow.e4
    bnez t0, Bottom_Slopes
    mfc2 b_right, vrow.e5
    sub t1, b_left, b_right
    bgtz t1, 1f
    move t0, b_left
    move t0, b_right
1:  addi t1, 1
    sltiu t1, t1, 3
    bnez t1, Bottom_Level
    lbu t2, RANGE_LOWEST(rec)
    bgt t0, t2, Bottom_Slopes
    nop
Bottom_Level:
    move b_left, t0
    b Edges_Done
    move b_right, t0
Bottom_Slopes:
    mfc2 b_left, vrow.e6
    mfc2 b_right, vrow.e7
Edges_Done:

    # The larger w uses as much as it can of its 31 bits.
    mfc2 t0, vleft_i.e2
    mfc2 t1, vright_i.e2
    bge t0, t1, 1f
    li t2, 0
    move t0, t1
1:  li t3, 14
2:  andi t1, t0, 0x4000
    bnez t1, 3f
    sll t0, 1
    bne t2, t3, 2b
    addi t2, 1
    li t2, 14
3:  li t0, 1
    sllv t1, t0, t2
    mtc2 t1, vofs.e3
    lbu t3, %lo(POWER)
    add t3, t2
    sllv t0, t0, t3             # one line down the texture
    mtc2 t0, vdown_f.e0
    srl t0, 16
    mtc2 t0, vdown_i.e0

    # Both edges level? Most pieces are a single triangle, upright on both sides.
    add t0, from, left
    sll t0, 16
    add t1, to, left
    sll t1, 16
    #define x_left  t0
    #define x_right t1
    bne t_left, t_right, Sloped
    nop
    bne b_left, b_right, Sloped
    nop
    bge t_left, b_left, Piece_Done
    move t4, t_left
    sw x_right, 0x18(out)
    sw zero, 0x1c(out)
    sw x_right, 0x08(out)
    sw zero, 0x0c(out)
    move t5, b_left
    jal Triangle_Left
    move t6, b_left
Piece_Done:
    beq to, stop, Page_Done
    move from, to
Columns:
    lw mask, %lo(MASK)
    nop
    and to, from, mask          # the end of a column
    sub to, mask
    ble to, stop, 1f
    nop
    move to, stop
1:  li t0, %lo(COMMANDS+ROOM-PIECE_BYTES)
    ble out, t0, Piece
    nop
    jal Send
    nop
    b Piece
    nop

    # The next page counts from its own first column.
Page_Done:
    lw t1, %lo(LAST)
    bge pagep, t1, Record_Done
    lbu flags, RANGE_FLAGS(rec)
    jal Turn
    lw t0, %lo(WIDTH)
    b Page
    nop

Record_Done:
    # Records take whole lines of 16 bytes.
    addi t1, pagep, 15
    li t2, ~15
    and t1, t2
Record_Next:
    sub t3, t1, rec
    lw t0, %lo(SOURCE)
    sub bytes, t3
    add t0, t3
    sw t0, %lo(SOURCE)
    blt t1, recs, Record
    move rec, t1
    bgtz bytes, Records_Load
    nop
    lui t4, 0xe700              # SYNC_PIPE, so that the state can change
    sw t4, 0x00(out)
    sw zero, 0x04(out)
    addi out, 8
    jal Send
    nop
    j RSPQ_Loop
    nop

    #############################################################
    # At least one edge crosses lines.
    #############################################################
Sloped:
    # No line may cross the whole piece. Then it goes on column by column.
    bge t_left, t_right, 1f     # where both upright edges have begun
    move t4, t_left
    move t4, t_right
1:  ble b_left, b_right, 1f     # and where the first one ends
    move t5, b_left
    move t5, b_right
1:  ble t4, t5, 1f
    nop
    b Columns
    andi flags, 0xfc
1:
    # Pixels for each line, 2^29 / step: a table with nine bits and one round of
    # Newton. Twice the step gives half of the result, which 32 bits can hold.
    vmudm vtmp, vone, vedges.h3
    vmadh vtmp, vone, vedges.h2
    vmadm vtmp, vone, vedges.h3
    vmadh va, vone, vedges.h2
    vmadn vb, vzero, vzero
    vrcph vtmp.e0, va.e0
    vrcpl vx_f.e0, vb.e0
    vrcph vx_i.e0, va.e4
    vrcpl vx_f.e4, vb.e4
    vrcph vx_i.e4, vzero.e0
    vmudl vtmp, vb, vx_f.h0
    vmadm vtmp, va, vx_f.h0
    vmadn vtmp, vb, vx_i.h0
    vsar vc, COP2_ACC_LO
    vsubc vc, vzero, vc
    vmudl vtmp, vc, vx_f.h0
    vmadn vac_f, vc, vx_i.h0
    vsar vac_i, COP2_ACC_MD
    # From the upper end of the edge to its first whole line
    srl t2, x_left, 16
    srl t3, x_right, 16
    mtc2 t2, vtmp.e2
    mtc2 t3, vtmp.e3
    mtc2 t2, vtmp.e6
    mtc2 t3, vtmp.e7
    vsubc vc, vzero, vline_f
    vmudl va, vc, vac_f
    vmadn va, vc, vac_i
    vmadh vx_i, vtmp, vone
    vmadn vx_f, vzero, vzero

    beq t_left, t_right, Lower
    nop
    # The lines before the lower edge begins, all of them if that is level
    bne b_left, b_right, 1f
    move t6, t4
    move t6, b_left
1:  bgt t_left, t_right, Top_Right
    sw t6, %lo(RSPQ_SCRATCH_MEM)
    ssv vx_i.e2,  0x18,out
    ssv vx_f.e2,  0x1a,out
    ssv vac_i.e2, 0x1c,out
    ssv vac_f.e2, 0x1e,out
    sw x_right, 0x08(out)
    sw zero, 0x0c(out)
    move t4, t_left
    jal Triangle_Left
    move t5, t_right
    b Lower_Rest
    nop
Top_Right:
    ssv vx_i.e3,  0x18,out
    ssv vx_f.e3,  0x1a,out
    ssv vac_i.e3, 0x1c,out
    ssv vac_f.e3, 0x1e,out
    sw x_left, 0x08(out)
    sw zero, 0x0c(out)
    move t4, t_right
    jal Triangle_Right
    move t5, t_left
Lower_Rest:
    beq b_left, b_right, Piece_Done
    lw t4, %lo(RSPQ_SCRATCH_MEM)
    b 1f
    nop
Lower:
    move t4, t_left
1:  bgt b_left, b_right, Lower_Left
    nop
    sw x_left, 0x18(out)
    sw zero, 0x1c(out)
    ssv vx_i.e6,  0x08,out
    ssv vx_f.e6,  0x0a,out
    ssv vac_i.e6, 0x0c,out
    ssv vac_f.e6, 0x0e,out
    move t5, b_left
    jal Triangle_Right
    move t6, b_right
    b Piece_Done
    nop
Lower_Left:
    sw x_right, 0x18(out)
    sw zero, 0x1c(out)
    ssv vx_i.e7,  0x08,out
    ssv vx_f.e7,  0x0a,out
    ssv vac_i.e7, 0x0c,out
    ssv vac_f.e7, 0x0e,out
    move t5, b_right
    jal Triangle_Left
    move t6, b_left
    b Piece_Done
    nop
    .endfunc

    #############################################################
    # Turn: count from a page that lies t0 / 2^16 of w away along the wall
    # Steps: only set the steps. Destroys t1 and t4.
    #############################################################
    .func Turn
Turn:
    vxor vc, vzero, vzero
    mtc2 t0, vc.e1
    mtc2 t0, vc.e5
    lbu t1, %lo(BACK)
    vmudl vtmp, vc, vbase_f.h2
    vmadn va, vc, vbase_i.h2
    vsar vb, COP2_ACC_MD
    beqz t1, 1f
    nop
    vsubc va, vzero, va
    vsub vb, vzero, vb
1:  vsubc vbase_f, vbase_f, va
    vsub vbase_i, vbase_i, vb
Steps:
    li t4, %lo(BASE)
    sqv vbase_i, 0x00,t4
    sqv vbase_f, 0x10,t4
    ldv vstep_i.e0, 0x08,t4
    ldv vstep_f.e0, 0x18,t4
    jr ra
    nop
    .endfunc

    #############################################################
    # Triangle_Left, Triangle_Right: with its upright edge on that side
    # t4, t5, t6: first line, line where the other side turns, end
    # The caller has stored the other side. Destroys t2, t3 and t4 to t6.
    #############################################################
    .func Triangle_Left
Triangle_Left:
    vor va, vzero, vleft_i
    vor vb, vzero, vleft_f
    sw x_left, 0x10(out)
    b Triangle
    lui t3, 0x0080
Triangle_Right:
    vor va, vzero, vright_i
    vor vb, vzero, vright_f
    sw x_right, 0x10(out)
    li t3, 0
Triangle:
    li t2, %lo(SCALED)
    lqv vc, 0x00,t2
    lqv vtmp, 0x10,t2
    sub t2, t4, center
    vand vc, vc, vofs.e3
    mtc2 t2, vofs.e2
    vor vc, vc, vtmp
    add t6, top
    sll t6, 2
    andi t6, 0x3fff
    or t6, t3
    or t6, op
    sw t6, 0x00(out)
    add t5, top
    sll t5, 18
    add t4, top
    sll t4, 2
    andi t4, 0x3fff
    or t5, t4
    sw t5, 0x04(out)
    sw zero, 0x14(out)
    vmudn vtmp, vb, vc
    vmadh vtmp, va, vc
    vmadn vtmp, vdown_f, vofs.e2
    vmadh va, vdown_i, vofs.e2
    vmadn vb, vzero, vzero
    sqv vzero, 0x40,out
    sqv vzero, 0x50,out
    sqv vdown_i, 0x80,out
    sqv vdown_f, 0x90,out
    vor vtmp, vzero, va.h3      # red, green and blue are the same
    sqv va, 0x60,out
    vor vc, vzero, vb.h3
    sqv vb, 0x70,out
    sdv vdown_i.e0, 0x88,out
    sqv vtmp, 0x20,out
    sdv vdown_f.e0, 0x98,out
    sqv vc, 0x30,out
    jr ra
    addi out, TRIANGLE
    .endfunc

    #############################################################
    # Send: give what there is to the RDP
    # Destroys t0 to t5, a0 to a2, s0 and s4.
    #############################################################
    .func Send
Send:
    lw s0, %lo(COPY_AT)
    li s4, %lo(COMMANDS)
    beqz s0, RDPQ_Send_Start
    nop
    # For the check with -DFD_CHECK_WALLS
    move ra2, ra
    sub t1, out, s4
    add t0, s0, t1
    sw t0, %lo(COPY_AT)
    jal DMAOut
    addi t0, t1, -1
    jr ra2
    li out, %lo(COMMANDS)
RDPQ_Send_Start:
    sw ra, %lo(RSPQ_SCRATCH_MEM)+4
    jal RDPQ_Send
    nop
    lw ra, %lo(RSPQ_SCRATCH_MEM)+4
    jr ra
    li out, %lo(COMMANDS)
    .endfunc

#include <rsp_rdpq.inc>
