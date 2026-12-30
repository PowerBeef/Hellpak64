# SPDX-License-Identifier: GPL-2.0-or-later
# Floors and ceilings on the RSP. The CPU sends whole planes: the first and
# last line of every column, a height, a texture and its light. This program
# finds the horizontal spans, places the texture on each and writes one RDP
# triangle, a single line high, per span. fdfloor.c has the C counterpart that
# the tests compare with, down to the last bit.
#include <rsp_queue.inc>
#include "fdfloor_layout.h"

    .set noreorder
    .set at

    .data
    RSPQ_BeginOverlayHeader
        RSPQ_DefineCommand Floor_View,  8
        RSPQ_DefineCommand Floor_Plane, 28
    RSPQ_EndOverlayHeader

    # For each distance level: texels in the page, then the words that depend
    # on its size. Five words per level.
    .align 2
LEVELS:
    #     offset  LOAD_BLOCK             SET_TILE_SIZE   SET_TILE
    .word 0,    (1<<24)|(1023<<12)|512,  (63<<14)|(63<<2), 0xf5400000|(4<<9), (6<<14)|(6<<4)
    .word 2048, (1<<24)|(255<<12)|1024,  (31<<14)|(31<<2), 0xf5400000|(2<<9), (5<<14)|(1<<10)|(5<<4)|1
    .word 2560, (1<<24)|(63<<12)|2048,   (15<<14)|(15<<2), 0xf5400000|(1<<9), (4<<14)|(2<<10)|(4<<4)|2

    RSPQ_BeginSavedState
VIEW:       .ds.b FLOOR_VIEW_BYTES
TEXTURE:    .ds.l 1
LOD:        .ds.l 1         # distance level in texture memory, or -1
TONE:       .ds.l 1         # brightness of the last span, or -1
    .ds.l 1
    RSPQ_EndSavedState

    .bss
    .align 4
TOPS:       .ds.b FLOOR_COLUMNS
BOTTOMS:    .ds.b FLOOR_COLUMNS
STARTS:     .ds.b 2*FLOOR_ROWS
    # Eight spans go through the vector unit at a time.
    .align 4
SLOPE_I:    .ds.b 16
SLOPE_F:    .ds.b 16
FIRST:      .ds.b 16
END:        .ds.b 16
LEFT:       .ds.b 16        # the same in pixels of the picture
RIGHT:      .ds.b 16
ROW:        .ds.b 16
FAR:        .ds.b 16
BRIGHT:     .ds.b 16
OUT_SI:     .ds.b 16
OUT_TI:     .ds.b 16
OUT_SF:     .ds.b 16
OUT_TF:     .ds.b 16
OUT_DSI:    .ds.b 16
OUT_DTI:    .ds.b 16
OUT_DSF:    .ds.b 16
OUT_DTF:    .ds.b 16
    # A triangle has 96 bytes and may need 96 of texture and light changes.
COMMANDS:   .ds.b 8*(96+96)

    .text
    #define last    s6      // first column behind the plane
    #define x       s5
    #define top0    s7      // span limits of the previous column
    #define bot0    fp
    #define top1    v0      // and of this one
    #define bot1    v1
    #define count   t6      // spans waiting, times two
    #define tone    t8      // brightness in the RDP
    #define luts    t9
    #define texture a3
    #define back    k0
    #define lod     k1      // distance level in texture memory
    #define out     s3

    #define vdist_i $v01
    #define vdist_f $v02
    #define vslo_i  $v03
    #define vslo_f  $v04
    #define vcol    $v05
    #define vsx_i   $v06
    #define vsx_f   $v07
    #define vtx_i   $v08
    #define vtx_f   $v09
    #define vs_i    $v10
    #define vs_f    $v11
    #define vt_i    $v12
    #define vt_f    $v13
    #define vtmp    $v14
    #define vedge   $v15
    #define vheight $v16    // e0 whole units, e1 fraction
    // The place of the view, pixels in a column and 32nds of a texel for its step
    #define vleft   vheight.e4
    #define vwide   vheight.e5
    #define vpart   vheight.e6
    #define vcam    $v17    // see fd_floor_view
    #define vstep   $v18
    #define vxi     $v19
    #define vxf     $v20
    #define vyi     $v21
    #define vyf     $v22
    #define vtone   $v23    // base and gain of two lines
    #define vbright $v24
    #define vbias   $v25    // ones

    #############################################################
    # Floor_View
    # a1: view parameters in memory. Forgets the state of the RDP.
    #############################################################
    .func Floor_View
Floor_View:
    li t0, -1
    sw zero, %lo(TEXTURE)
    sw t0, %lo(LOD)
    sw t0, %lo(TONE)
    move s0, a1
    li s4, %lo(VIEW)
    j DMAIn
    li t0, DMA_SIZE(FLOOR_VIEW_BYTES, 1)
    .endfunc

    #############################################################
    # Floor_Plane
    # a0: first column << 12 | last column
    # a1: first lines of the columns. The last lines follow in another row.
    # a2: height over or under the eye, 16.16
    # a3: texture page
    # 16: 16 colors
    # 20: base << 16 | gain of the brightness, in 64ths. The middle of line i from
    #     the horizon has base + (2*i+1) * gain.
    # 24: a second such line. The lower one counts.
    #############################################################
    .func Floor_Plane
Floor_Plane:
    lw luts, CMD_ADDR(16, 28)
    srl x, a0, 12
    andi x, 0xfff
    andi last, a0, 0xfff
    srl t0, a2, 16
    mtc2 t0, vheight.e0
    mtc2 a2, vheight.e1
    li t3, %lo(VIEW)
    ldv vheight.e4, FLOOR_LEFT,t3
    lqv vcam,  0x00,t3
    lqv vstep, 0x10,t3
    vor vbias, vzero, K1
    li t0, 255*64
    mtc2 t0, vtone.e4
    lw t0, CMD_ADDR(20, 28)
    lw t1, CMD_ADDR(24, 28)
    lw tone, %lo(TONE)
    mtc2 t0, vtone.e1
    mtc2 t1, vtone.e3
    srl t0, 16
    srl t1, 16
    mtc2 t0, vtone.e0
    mtc2 t1, vtone.e2
    # Whole 8 byte units around the columns in use
    andi t3, x, 0xff8
    add s0, a1, t3
    addi s4, t3, %lo(TOPS)
    ori t0, last, 7
    sub t0, t3                  # length - 1
    move t3, s0
    jal DMAInAsync
    move t4, s4
    lhu s0, %lo(VIEW)+FLOOR_ROW
    add s0, t3
    jal DMAIn
    addi s4, t4, FLOOR_COLUMNS
    vor vxi, vzero, vcam.e0
    vor vxf, vzero, vcam.e1
    vor vyi, vzero, vcam.e2
    vor vyf, vzero, vcam.e3

    # The RDP may still hold this texture from the previous plane.
    lw t0, %lo(TEXTURE)
    beq t0, texture, 1f
    lw lod, %lo(LOD)
    li lod, -1
    sw texture, %lo(TEXTURE)
1:  li count, 0
    li top0, 255
    li bot0, 0
    addi last, 1

Column:
    lbu top1, %lo(TOPS)(x)
    lbu bot1, %lo(BOTTOMS)(x)
Compare:
    bne top1, top0, Close_Top
    addi t0, top1, -255
    beqz t0, Next               # both empty
    nop
    beq bot1, bot0, Next
    nop

    # Rows that end before this column, from the top
Close_Top:
    bnez t0, 1f                 # an empty column has no last row
    nop
    li bot1, 0
1:  bge top0, top1, Close_Bottom
    nop
    blt bot0, top0, Close_Bottom
    nop
    jal Span
    move t0, top0
    b 1b
    addi top0, 1
    # and from the bottom
Close_Bottom:
    bge bot1, bot0, Open_Top
    nop
    blt bot0, top0, Open_Top
    nop
    jal Span
    move t0, bot0
    b Close_Bottom
    addi bot0, -1
    # Rows that begin in this column: from its top to the one before
Open_Top:
    addi t3, bot1, 1
    ble t3, top0, 1f
    move t5, t3
    move t5, top0
1:  bge top1, t5, Open_Bottom
    move t2, top1               # first row that is still to come
    move t2, t5
    sll t4, top1, 1
    sll t5, 1
2:  addi t4, 2
    bne t4, t5, 2b
    sh x, %lo(STARTS)-2(t4)
    # and from the one before to its bottom
Open_Bottom:
    bgt t2, bot0, 1f
    move t4, t2
    addi t4, bot0, 1
1:  bge t4, t3, Next
    sll t4, 1
    sll t3, 1
2:  addi t4, 2
    bne t4, t3, 2b
    sh x, %lo(STARTS)-2(t4)

Next:
    move top0, top1
    beq x, last, Plane_Done
    move bot0, bot1
    addi x, 1
    bne x, last, Column
    nop
    # An empty column behind the last one closes all rows.
    li top1, 255
    b Compare
    li bot1, 0

Plane_Done:
    beqz count, 1f
    nop
    jal Flush
    nop
1:  sw tone, %lo(TONE)
    j RSPQ_Loop
    sw lod, %lo(LOD)
    .endfunc

    #############################################################
    # Span: row t0, from its recorded start up to column x
    # Destroys t1-t5, and everything that Flush does.
    #############################################################
    .func Span
Span:
    lh t2, %lo(VIEW)+FLOOR_MIDDLE
    sll t1, t0, 1
    lhu t1, %lo(STARTS)(t1)
    # The slope table counts rows from the horizon, in both directions.
    sub t3, t0, t2
    sra t4, t3, 31
    xor t3, t4
    sll t3, 2
    lhu t4, %lo(VIEW)+FLOOR_SLOPES+0(t3)
    lhu t5, %lo(VIEW)+FLOOR_SLOPES+2(t3)
    sh t0, %lo(ROW)(count)
    sh t1, %lo(FIRST)(count)
    sh x, %lo(END)(count)
    sh t4, %lo(SLOPE_I)(count)
    sh t5, %lo(SLOPE_F)(count)
    addi count, 2
    addi t0, count, -16
    bnez t0, JrRa
    nop
    # fallthrough!
    .endfunc

    #############################################################
    # Flush: turn the waiting spans into triangles
    # Preserves x, last, the span limits, tone, luts, texture and lod.
    #############################################################
    .func Flush
Flush:
    li s1, %lo(SLOPE_I)
    lqv vslo_i, SLOPE_I-SLOPE_I,s1
    lqv vslo_f, SLOPE_F-SLOPE_I,s1
    lqv vcol,   FIRST-SLOPE_I,s1
    lqv vbright, ROW-SLOPE_I,s1
    # Distance = height * slope. Limited to 32767.99 near the horizon.
    vmudl vtmp,    vslo_f, vheight.e1
    vmadm vtmp,    vslo_i, vheight.e1
    vmadn vtmp,    vslo_f, vheight.e0
    vmadh vdist_i, vslo_i, vheight.e0
    vmadn vdist_f, vzero,  vzero
    # Texture steps from one column to the next
    vmudl vtmp,    vdist_f, vstep.e1
    vmadm vtmp,    vdist_i, vstep.e1
    vmadn vtmp,    vdist_f, vstep.e0
    vmadh vsx_i,   vdist_i, vstep.e0
    vmadn vsx_f,   vzero,   vzero
    vmudl vtmp,    vdist_f, vstep.e3
    vmadm vtmp,    vdist_i, vstep.e3
    vmadn vtmp,    vdist_f, vstep.e2
    vmadh vtx_i,   vdist_i, vstep.e2
    vmadn vtx_f,   vzero,   vzero
    # Both ends in pixels
    lqv vedge,  END-SLOPE_I,s1
    vmudh vtmp, vbias, vleft
    vmadh vtmp, vcol, vwide
    sqv vtmp, LEFT-SLOPE_I,s1
    vmudh vtmp, vbias, vleft
    vmadh vtmp, vedge, vwide
    sqv vtmp, RIGHT-SLOPE_I,s1
    # Columns from the middle of the view
    vsubc vcol, vcol, vstep.e4
    # Brightness by the distance from the horizon, twice the lines and one
    vaddc vbright, vbright, vbright
    vsubc vbright, vbright, vstep.e7
    vabs vbright, vbright, vbright
    vmudh vtmp, vbright, vtone.e1
    vmadh vs_i, vbias, vtone.e0
    vmudh vtmp, vbright, vtone.e3
    vmadh vs_f, vbias, vtone.e2
    vlt vs_i, vs_i, vs_f
    vge vs_i, vs_i, vstep.e6
    vlt vs_i, vs_i, vtone.e4
    sqv vs_i, BRIGHT-SLOPE_I,s1
    # Place = eye + distance * direction + columns * step, modulo 65536
    vmudl vtmp, vdist_f, vcam.e5
    vmadm vtmp, vdist_i, vcam.e5
    vmadn vtmp, vdist_f, vcam.e4
    vmadh vtmp, vdist_i, vcam.e4
    vmadn vtmp, vsx_f,   vcol
    vmadh vtmp, vsx_i,   vcol
    vmadn vtmp, vxf,     K1
    vmadh vtmp, vxi,     K1
    vsar  vs_i, COP2_ACC_MD
    vsar  vs_f, COP2_ACC_LO
    vmudl vtmp, vdist_f, vcam.e7
    vmadm vtmp, vdist_i, vcam.e7
    vmadn vtmp, vdist_f, vcam.e6
    vmadh vtmp, vdist_i, vcam.e6
    vmadn vtmp, vtx_f,   vcol
    vmadh vtmp, vtx_i,   vcol
    vmadn vtmp, vyf,     K1
    vmadh vtmp, vyi,     K1
    vsar  vt_i, COP2_ACC_MD
    vsar  vt_f, COP2_ACC_LO
    # The RDP counts 32nds of a texel. The texture repeats after 64.
    vand  vs_i, vs_i, vstep.e5
    vand  vt_i, vt_i, vstep.e5
    sqv   vdist_i, FAR-SLOPE_I,s1
    vmudn vs_f, vs_f, K32
    vmadh vs_i, vs_i, K32
    vmudn vt_f, vt_f, K32
    vmadh vt_i, vt_i, K32
    sqv   vs_f, OUT_SF-SLOPE_I,s1
    vmudn vsx_f, vsx_f, vpart
    sqv   vs_i, OUT_SI-SLOPE_I,s1
    vmadh vsx_i, vsx_i, vpart
    sqv   vt_f, OUT_TF-SLOPE_I,s1
    vmudn vtx_f, vtx_f, vpart
    sqv   vt_i, OUT_TI-SLOPE_I,s1
    vmadh vtx_i, vtx_i, vpart
    sqv   vsx_f, OUT_DSF-SLOPE_I,s1
    sqv   vsx_i, OUT_DSI-SLOPE_I,s1
    sqv   vtx_f, OUT_DTF-SLOPE_I,s1
    sqv   vtx_i, OUT_DTI-SLOPE_I,s1

    move back, ra
    li s2, 0
    li out, %lo(COMMANDS)
Triangle:
    # Distance level
    lhu t0, %lo(FAR)(s2)
    lhu t1, %lo(VIEW)+FLOOR_NEAR
    lhu t2, %lo(VIEW)+FLOOR_NEAR+2
    slt t1, t0, t1
    slt t2, t0, t2
    add t1, t2
    li t2, 2
    sub s4, t2, t1              # 0, 1 or 2
    bne s4, lod, Material
    lhu t3, %lo(BRIGHT)(s2)
Material_Done:
    srl t3, 6
    beq t3, tone, 1f
    sll t0, t3, 8
    move tone, t3
    or t0, t3
    sll t0, 8
    or t0, t3
    sll t0, 8
    ori t0, 0xff
    lui t1, 0xfa00              # SET_PRIM_COLOR
    sw t1, 0x00(out)
    sw t0, 0x04(out)
    addi out, 0x08
1:
    lhu t0, %lo(ROW)(s2)
    lhu t1, %lo(VIEW)+FLOOR_TOP
    lhu t2, %lo(LEFT)(s2)
    lhu t3, %lo(RIGHT)(s2)
    sll t0, 2
    add t0, t1                  # first line, in quarters
    sll t2, 16
    sll t3, 16
    lui t1, 0x0a80              # textured triangle, left major
    addi t4, t0, 4
    or t1, t4
    sll t4, 16
    or t4, t0
    sw t1, 0x00(out)
    sw t4, 0x04(out)
    sw t3, 0x08(out)
    sw zero, 0x0c(out)
    sw t2, 0x10(out)
    sw zero, 0x14(out)
    sw t3, 0x18(out)
    sw zero, 0x1c(out)
    lhu t0, %lo(OUT_SI)(s2)
    lhu t1, %lo(OUT_TI)(s2)
    lhu t2, %lo(OUT_DSI)(s2)
    lhu t3, %lo(OUT_DTI)(s2)
    sh t0, 0x20(out)
    sh t1, 0x22(out)
    sw zero, 0x24(out)
    sh t2, 0x28(out)
    sh t3, 0x2a(out)
    sw zero, 0x2c(out)
    lhu t0, %lo(OUT_SF)(s2)
    lhu t1, %lo(OUT_TF)(s2)
    lhu t2, %lo(OUT_DSF)(s2)
    lhu t3, %lo(OUT_DTF)(s2)
    sh t0, 0x30(out)
    sh t1, 0x32(out)
    sw zero, 0x34(out)
    sh t2, 0x38(out)
    sh t3, 0x3a(out)
    sw zero, 0x3c(out)
    sdv vzero, 0x40,out
    sdv vzero, 0x48,out
    sdv vzero, 0x50,out
    sdv vzero, 0x58,out
    addi s2, 2
    bne s2, count, Triangle
    addi out, 0x60

    jal RDPQ_Send
    li s4, %lo(COMMANDS)
    jr back
    li count, 0

    # Another size of the texture, s4. With a new texture come its colors.
Material:
    lui t4, 0xe800              # SYNC_TILE
    sw t4, 0x00(out)
    sw zero, 0x04(out)
    sll t2, s4, 4
    sll t5, s4, 2
    add t2, t5                  # 20 bytes per level
    lui t4, 0xe600              # SYNC_LOAD
    sw t4, 0x08(out)
    sw zero, 0x0c(out)
    lui t4, 0xf510              # tile 1 loads the texture
    lui t5, 0x0100
    sw t4, 0x10(out)
    sw t5, 0x14(out)
    li t4, 0xfd100000|63
    lw t5, %lo(LEVELS)+0(t2)
    add t5, texture
    sw t4, 0x18(out)
    sw t5, 0x1c(out)
    lui t4, 0xf300              # LOAD_BLOCK
    lw t5, %lo(LEVELS)+4(t2)
    sw t4, 0x20(out)
    sw t5, 0x24(out)
    lui t4, 0xf200              # SET_TILE_SIZE
    lw t5, %lo(LEVELS)+8(t2)
    sw t4, 0x28(out)
    sw t5, 0x2c(out)
    bgez lod, 1f
    addi out, 0x30
    li t1, 0xf5800000|256       # tile 2 loads the palette
    lui t5, 0x0200
    sw t1, 0x00(out)
    sw t5, 0x04(out)
    li t1, 0xfd100000|15
    sw t1, 0x08(out)
    sw luts, 0x0c(out)
    lui t1, 0xf000              # LOAD_TLUT
    li t5, (2<<24)|(15<<14)
    sw t1, 0x10(out)
    sw t5, 0x14(out)
    addi out, 0x18
1:  lw t1, %lo(LEVELS)+12(t2)
    lw t5, %lo(LEVELS)+16(t2)
    move lod, s4
    sw t1, 0x00(out)
    sw t5, 0x04(out)
    j Material_Done
    addi out, 0x08
    .endfunc

#include <rsp_rdpq.inc>
