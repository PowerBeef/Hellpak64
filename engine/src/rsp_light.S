# SPDX-License-Identifier: GPL-2.0-or-later
# The light over a finished view, on the RSP. Every cell of 10 x 14 pixels or so
# gets a color and a strength from four pixels of the view, blurred over its
# neighbors, and from the room, the walls and the events of the moment. The RDP
# then blends the cells over the picture. fdfx.c has the C counterpart that the
# tests compare with, down to the last bit.
#include <rsp_queue.inc>
#include "fdlight_layout.h"

    .set noreorder
    .set at

    .data
    RSPQ_BeginOverlayHeader
        RSPQ_DefineCommand Light_View, 8
    RSPQ_EndOverlayHeader

    .align 4
CONST1: .half 160<<7, 24, 1550, 18, 48, 97, 125, 255
CONST2: .half 25, 191, 11, 38, 31, 6150, -2, 0
    # 65535/n. The strengths of all lights add up to less than this.
#define WEIGHTS 352
INVERSE:
    .half 65535
    .set n, 1
    .rept WEIGHTS-1
    .half 65535/n
    .set n, n+1
    .endr

    RSPQ_EmptySavedState

    .bss
    .align 4
VIEW:       .ds.b LIGHT_BYTES
    .align 4
PIXELS:     .ds.b LIGHT_STRIDE  # one line of the view
    # The sum of the four pixels of each cell, and nothing on either side
    .align 4
BEFORE:     .ds.b 16
SUMS:       .ds.b 2*LIGHT_COLUMNS+16
    # Blurred along the row: red, green, blue and the cuts, 32 bytes each
#define SLOT 128
SLOTS:      .ds.b 3*SLOT
SPOTS:      .ds.b LIGHT_SPOT_PLANES*LIGHT_COLUMNS
INDEX:      .ds.b 32
OUT:        .ds.b 4*LIGHT_COLUMNS

    .text
    #define above   a1          // slots of three rows
    #define here    a2
    #define below   a3
    #define lines   s5          // next address of pixels in VIEW
    #define out     s6
    #define cuts    s7
    #define spots   fp
    #define width   t8
    #define left    t9          // rows still to come
    #define back    k0
    #define line    k1
    #define unread  s3          // rows whose pixels are not yet on their way
    #define index   a0

    #define vline   $v01        // ar ag ab 2*horizon 1764-d d
    #define vroom   $v02        // exposure strength damage pickup, red green blue
    #define vc1     $v03
    #define vc2     $v04
    #define vur     $v05
    #define vug     $v06
    #define vub     $v07
    #define vmr     $v08
    #define vmg     $v09
    #define vmb     $v10
    #define vlr     $v11
    #define vlg     $v12
    #define vlb     $v13
    #define vr      $v14
    #define vg      $v15
    #define vb      $v16
    #define vnear   $v17
    #define vacross $v18
    #define vfog    $v19
    #define vpulse  $v20
    #define vhit    $v21
    #define vadd_   $v22
    #define vsum    $v23
    #define vk      $v24
    #define vveil   $v25        // red green blue 256*strength, glow: from, gain, red mask
    #define vcover  $v26
    #define vtmp    $v27
    #define vspot   $v28
    #define vgain   $v29

    # Replace eight byte offsets in INDEX by the entries of a table
    .macro lookup table
    lhu t0, %lo(INDEX)+0
    lhu t1, %lo(INDEX)+2
    lhu t2, %lo(INDEX)+4
    lhu t3, %lo(INDEX)+6
    lhu t0, %lo(\table)(t0)
    lhu t1, %lo(\table)(t1)
    lhu t2, %lo(\table)(t2)
    lhu t3, %lo(\table)(t3)
    sh t0, %lo(INDEX)+0
    sh t1, %lo(INDEX)+2
    sh t2, %lo(INDEX)+4
    sh t3, %lo(INDEX)+6
    lhu t0, %lo(INDEX)+8
    lhu t1, %lo(INDEX)+10
    lhu t2, %lo(INDEX)+12
    lhu t3, %lo(INDEX)+14
    lhu t0, %lo(\table)(t0)
    lhu t1, %lo(\table)(t1)
    lhu t2, %lo(\table)(t2)
    lhu t3, %lo(\table)(t3)
    sh t0, %lo(INDEX)+8
    sh t1, %lo(INDEX)+10
    sh t2, %lo(INDEX)+12
    sh t3, %lo(INDEX)+14
    .endm

    #############################################################
    # Light_View
    # a1: parameters of the view in memory, see fdlight_layout.h
    #############################################################
    .func Light_View
Light_View:
    move s0, a1
    li s4, %lo(VIEW)
    jal DMAIn
    li t0, DMA_SIZE(LIGHT_BYTES, 1)
    lw out, %lo(VIEW)+LIGHT_OUT
    lw cuts, %lo(VIEW)+LIGHT_CUTS
    lw spots, %lo(VIEW)+LIGHT_SPOTS
    lhu width, %lo(VIEW)+LIGHT_WIDTH
    lhu left, %lo(VIEW)+LIGHT_HEIGHT
    li s1, %lo(CONST1)
    lqv vc1, 0x00,s1
    lqv vc2, 0x10,s1
    li s1, %lo(VIEW)
    lqv vroom, LIGHT_ROOM,s1
    lqv vveil, LIGHT_VEIL,s1
    li lines, %lo(VIEW)+LIGHT_LINES+LIGHT_PIXELS
    li line, %lo(VIEW)+LIGHT_LINES
    move unread, left
    vadd vtmp, vzero, vzero     # compares would see flags left by others
    # No glow above the first row, no cuts, no spots
    li t0, %lo(SLOTS)
    li t1, %lo(SPOTS)+LIGHT_SPOT_PLANES*LIGHT_COLUMNS
1:  sqv vzero, 0x00,t0
    addi t0, 16
    bne t0, t1, 1b
    nop
    sh zero, %lo(BEFORE)+14
    li index, %lo(INDEX)
    li above, %lo(SLOTS)
    li here, %lo(SLOTS)+SLOT
    li below, %lo(SLOTS)+2*SLOT
    jal First
    nop
    jal Upper
    nop
    jal Blur
    move s2, here
Row:
    addi t0, left, -1
    beqz t0, Last
    nop
    jal Blur
    move s2, below
    b Shade
    nop
Last:
    jal DMAWaitIdle
    nop
    sqv vzero, 0x00,below
    sqv vzero, 0x10,below
    sqv vzero, 0x20,below
    sqv vzero, 0x30,below
    sqv vzero, 0x40,below
    sqv vzero, 0x50,below

    # ---- One row of cells ----------------------------------------
Shade:
    lqv vline, 0x00,line
    addi line, 16
    beqz spots, 1f
    move s0, spots
    li s4, %lo(SPOTS)
    jal DMAIn
    li t0, DMA_SIZE(LIGHT_SPOT_PLANES*LIGHT_COLUMNS, 1)
    addi spots, LIGHT_SPOT_PLANES*LIGHT_COLUMNS
1:  li s1, %lo(VIEW)+LIGHT_DEPTH
    li s2, %lo(VIEW)+LIGHT_ACROSS
    li v0, %lo(SPOTS)
    li v1, %lo(OUT)
    move t4, above
    move t5, here
    move t6, below
    add t7, t4, width
Cells:
    # Blur upright, except where the edge of a wall is in the way
    luv vtmp, 0x60,t5
    luv vur, 0x00,t4
    vand vspot, vtmp, K512                          # CUT_ABOVE << 7
    luv vug, 0x20,t4
    luv vub, 0x40,t4
    veq vspot, vspot, vzero
    luv vmr, 0x00,t5
    vmrg vur, vur, vzero
    luv vmg, 0x20,t5
    vmrg vug, vug, vzero
    luv vmb, 0x40,t5
    vmrg vub, vub, vzero
    luv vlr, 0x00,t6
    vand vspot, vtmp, K1024                         # CUT_BELOW << 7
    luv vlg, 0x20,t6
    luv vlb, 0x40,t6
    veq vspot, vspot, vzero
    luv vnear, 0x00,s1
    vmrg vlr, vlr, vzero
    lqv vacross, 0x00,s2
    vmrg vlg, vlg, vzero
    vmrg vlb, vlb, vzero
    vmudm vr, vur, K512
    vmadm vr, vmr, K1024
    vmadm vr, vlr, K512
    vmudm vg, vug, K512
    vmadm vg, vmg, K1024
    vmadm vg, vlg, K512
    vmudm vb, vub, K512
    vmadm vb, vmb, K1024
    vmadm vb, vlb, K512
    # Strength of the glow: half of the brightest color, at most 48. Its color
    # keeps its full brightness then.
    vge vtmp, vr, vg
    vge vtmp, vtmp, vb
    vadd vsum, vtmp, K1
    vand vspot, vtmp, vc2.e6
    vmudl vsum, vsum, K32768
    vge vk, vtmp, vc1.e5                            # over 96?
    cfc2 t0, COP2_CTRL_VCC
    vlt vsum, vsum, vc1.e4
    sqv vspot, 0x00,index
    andi t0, 0xff
    beqz t0, 1f
    vor vk, vzero, K128
    lookup INVERSE
    lqv vtmp, 0x00,index
    vmudl vtmp, vtmp, vc2.e5
    vlt vk, vtmp, K128
1:
    # Haze, stronger near the horizon and far away
    vsub vtmp, vzero, vnear
    vadd vtmp, vtmp, vc1.e0
    vmudl vnear, vnear, K512
    vmudm vfog, vtmp, vline.e3
    # The flash of the player's own shot, stronger on near walls
    vsub vpulse, vzero, vacross
    vadd vpulse, vpulse, vline.e4
    vadd vtmp, vnear, vc1.e1
    vadd vfog, vfog, vroom.e0
    vge vpulse, vpulse, vzero
    vmudh vtmp, vtmp, vroom.e1
    vmudh vpulse, vpulse, K4
    vadd vsum, vsum, vfog
    vmudl vpulse, vpulse, vtmp
    # Red and gold from the edges of a split view
    vadd vtmp, vacross, vline.e5
    vlt vtmp, vtmp, vc1.e2
    vadd vsum, vsum, vpulse
    vmudl vadd_, vtmp, K4096
    vadd vhit, vadd_, vc1.e3
    vmudh vadd_, vadd_, vroom.e3
    vmudh vhit, vhit, vroom.e2
    vmudl vadd_, vadd_, K1024
    vmudl vhit, vhit, K1024
    luv vspot, 0x60,v0
    vadd vsum, vsum, vadd_
    vmudl vspot, vspot, K512
    vadd vsum, vsum, vhit
    luv vur, 0x00,v0
    luv vug, 0x20,v0
    vadd vsum, vsum, vspot
    luv vub, 0x40,v0
    vmudl vur, vur, K512
    vmudl vug, vug, K512
    # All of it covers up to 125 of 255. A tint of the whole view, which is
    # there with one player, lies under that and gets what is left.
    vlt vcover, vsum, vc1.e6
    vmudl vub, vub, K512
    vsub vnear, vzero, vcover
    vadd vnear, vnear, K256
    vmudl vnear, vnear, vveil.e3
    vadd vsum, vsum, vnear
    vadd vcover, vcover, vnear
    vadd vtmp, vsum, vsum
    # Color times strength, summed up over all lights
    vmudh vmr, vfog,   vline.e0
    sqv vtmp, 0x00,index
    vmadh vmr, vr,     vk
    vmadh vmr, vpulse, vroom.e4
    vmadh vmr, vhit,   vc1.e7
    vmadh vmr, vadd_,  vc1.e7
    vmadh vmr, vspot,  vur
    vmadh vmr, vnear,  vveil.e0
    vsar vmr, COP2_ACC_HI
    vsar vlr, COP2_ACC_MD
    vmudh vmg, vfog,   vline.e1
    vmadh vmg, vg,     vk
    vmadh vmg, vpulse, vroom.e5
    vmadh vmg, vhit,   vc2.e0
    vmadh vmg, vadd_,  vc2.e1
    vmadh vmg, vspot,  vug
    vmadh vmg, vnear,  vveil.e1
    vsar vmg, COP2_ACC_HI
    vsar vlg, COP2_ACC_MD
    vmudh vmb, vfog,   vline.e2
    vmadh vmb, vb,     vk
    vmadh vmb, vpulse, vroom.e6
    vmadh vmb, vhit,   vc2.e2
    vmadh vmb, vadd_,  vc2.e3
    vmadh vmb, vspot,  vub
    vmadh vmb, vnear,  vveil.e2
    vsar vmb, COP2_ACC_HI
    vsar vlb, COP2_ACC_MD
    # Back to a color of full brightness
    lookup INVERSE
    lqv vgain, 0x00,index
    vmudl vtmp, vlr, vgain
    vmadm vtmp, vmr, vgain
    vmadn vr, vzero, vzero
    vmudl vtmp, vlg, vgain
    vmadm vtmp, vmg, vgain
    vmadn vg, vzero, vzero
    vmudl vtmp, vlb, vgain
    vmadm vtmp, vmb, vgain
    vmadn vb, vzero, vzero
    vmudn vr, vr, K256
    vmudn vb, vb, K256
    addi t4, 8
    vor vr, vr, vg
    addi t5, 8
    vor vb, vb, vcover
    addi t6, 8
    addi s1, 8
    ssv vr.e0, 0x00,v1
    ssv vb.e0, 0x02,v1
    ssv vr.e1, 0x04,v1
    ssv vb.e1, 0x06,v1
    ssv vr.e2, 0x08,v1
    ssv vb.e2, 0x0a,v1
    ssv vr.e3, 0x0c,v1
    ssv vb.e3, 0x0e,v1
    ssv vr.e4, 0x10,v1
    ssv vb.e4, 0x12,v1
    ssv vr.e5, 0x14,v1
    ssv vb.e5, 0x16,v1
    ssv vr.e6, 0x18,v1
    ssv vb.e6, 0x1a,v1
    ssv vr.e7, 0x1c,v1
    ssv vb.e7, 0x1e,v1
    addi s2, 16
    addi v0, 8
    bne t4, t7, Cells
    addi v1, 32

    # Send the row off. The next one takes much longer than that.
    li s4, %lo(OUT)
    move s0, out
    sll t0, width, 2
    add out, t0
    jal DMAOutAsync
    addi t0, -1
    addi left, -1
    move t0, above
    move above, here
    move here, below
    bnez left, Row
    move below, t0
    jal DMAWaitIdle
    nop
    j RSPQ_Loop
    nop
    .endfunc

    #############################################################
    # First: start to load the first line of the next row of cells, if any
    #############################################################
    .func First
First:
    beqz unread, JrRa
    nop
    lw s0, 0(lines)
    # fallthrough!
    .endfunc
    # Start to load a line of the view
    .func Load
Load:
    li s4, %lo(PIXELS)
    sll t0, width, 4
    sll t1, width, 2
    add t0, t1                  # ten pixels for each cell
    j DMAInAsync
    addi t0, -1
    .endfunc

    #############################################################
    # Add: look at two pixels of each cell in PIXELS and add what they give to
    # SUMS: red, green and blue from 0 to 7, in five bits each so that four of them
    # add up. The first one lies 80 bytes before s1.
    #
    # The lowest bit of a pixel is 0 where a bright color shines. See fd_glow_part.
    #############################################################
    .func Add
Add:
    li t5, %lo(SUMS)
    add t6, t5, width
    add t6, width
1:  lsv vur.e0, -80,s1
    lsv vug.e0, -68,s1
    lsv vur.e1, -60,s1
    lsv vug.e1, -48,s1
    lsv vur.e2, -40,s1
    lsv vug.e2, -28,s1
    lsv vur.e3, -20,s1
    lsv vug.e3, -8,s1
    lsv vur.e4, 0,s1
    lsv vug.e4, 12,s1
    lsv vur.e5, 20,s1
    lsv vug.e5, 32,s1
    lsv vur.e6, 40,s1
    lsv vug.e6, 52,s1
    lsv vur.e7, 60,s1
    lsv vug.e7, 72,s1
    addi s1, 160
    vmudl vmr, vur, K32                             # red
    vmudl vlr, vug, K32
    vmudl vmg, vur, K1024                           # green
    vmudl vlg, vug, K1024
    vmudl vmb, vur, K32768                          # blue
    vmudl vlb, vug, K32768
    vand vmg, vmg, vc2.e4
    vand vlg, vlg, vc2.e4
    vand vmb, vmb, vc2.e4
    vand vlb, vlb, vc2.e4
    vand vur, vur, K1
    vge vr, vmr, vmg
    vand vug, vug, K1
    vge vg, vlr, vlg
    vge vr, vr, vmb
    vge vg, vg, vlb
    vsub vr, vr, vveil.e4
    vsub vg, vg, vveil.e4
    veq vtmp, vur, vzero
    vmrg vr, vr, vzero
    veq vtmp, vug, vzero
    vmrg vg, vg, vzero
    vge vr, vr, vzero
    vge vg, vg, vzero
    vmudn vr, vr, vveil.e5
    vmudn vg, vg, vveil.e5
    lqv vub, 0x00,t5
    vmudn vmr, vmr, vmr
    vmudn vlr, vlr, vlr
    vmudn vmg, vmg, vmg
    vmudn vlg, vlg, vlg
    vmudn vmb, vmb, vmb
    vmudn vlb, vlb, vlb
    vmudl vmr, vmr, vr
    vmudl vlr, vlr, vg
    vmudl vmg, vmg, vr
    vmudl vlg, vlg, vg
    vmudl vmb, vmb, vr
    vmudl vlb, vlb, vg
    vadd vmr, vmr, K64
    vadd vlr, vlr, K64
    vadd vmg, vmg, K64
    vadd vlg, vlg, K64
    vadd vmb, vmb, K64
    vadd vlb, vlb, K64
    vmudl vmr, vmr, K512
    vmudl vlr, vlr, K512
    vmudl vmg, vmg, K512
    vmudl vlg, vlg, K512
    vmudl vmb, vmb, K512
    vmudl vlb, vlb, K512
    addi t5, 16
    vadd vmr, vmr, vlr
    vadd vmg, vmg, vlg
    vadd vmb, vmb, vlb
    vmudn vtmp, vmr, K1
    vmadn vtmp, vmg, K32
    vmadn vtmp, vmb, K1024
    vadd vub, vub, vtmp
    bne t5, t6, 1b
    sqv vub, -0x10,t5
    jr ra
    nop
    .endfunc

    #############################################################
    # Blur: add up the four pixels of each cell in PIXELS and blur along the row
    # into slot s2. After that the next row of cells is half done.
    #############################################################
    .func Blur
Blur:
    move back, ra
    beqz cuts, 1f
    move s0, cuts
    addi s4, s2, 0x60
    jal DMAIn
    li t0, DMA_SIZE(LIGHT_COLUMNS, 1)
    addi cuts, LIGHT_COLUMNS
1:  jal DMAWaitIdle
    nop
    jal Add
    li s1, %lo(PIXELS)+6+80
    jal First
    nop

    li s1, %lo(SUMS)
    addi t0, s1, -2
    addi t1, s1, 2
    add t2, s2, width
3:  lqv vub, 0x00,t0
    lrv vub, 0x10,t0
    luv vtmp, 0x60,s2
    lqv vmb, 0x00,s1
    vand vk, vtmp, K128                             # CUT_LEFT << 7
    lqv vlb, 0x00,t1
    lrv vlb, 0x10,t1
    veq vk, vk, vzero
    vmrg vub, vub, vzero
    vand vk, vtmp, K256                             # CUT_RIGHT << 7
    vand vmr, vmb, vc2.e4
    veq vk, vk, vzero
    vmrg vlb, vlb, vzero
    vand vur, vub, vc2.e4
    vadd vmr, vmr, vmr
    vand vlr, vlb, vc2.e4
    vmudl vug, vub, K2048                           # >> 5
    vmudl vmg, vmb, K2048
    vmudl vlg, vlb, K2048
    vadd vr, vur, vmr
    vand vug, vug, vc2.e4
    vand vmg, vmg, vc2.e4
    vand vlg, vlg, vc2.e4
    vadd vr, vr, vlr
    vmudl vub, vub, K64                             # >> 10
    vadd vmg, vmg, vmg
    vmudl vmb, vmb, K64
    vadd vg, vug, vlg
    vmudl vlb, vlb, K64
    vadd vg, vg, vmg
    vadd vmb, vmb, vmb
    vadd vb, vub, vlb
    vmudn vr, vr, K256
    vmudn vg, vg, K256
    vadd vb, vb, vmb
    spv vr, 0x00,s2
    vmudn vb, vb, K256
    spv vg, 0x20,s2
    addi t0, 16
    addi t1, 16
    spv vb, 0x40,s2
    addi s2, 8
    bne s2, t2, 3b
    addi s1, 16
    # fallthrough!
Half:
    beqz unread, 1f
    li t0, %lo(SUMS)
    sqv vzero, 0x00,t0
    sqv vzero, 0x10,t0
    sqv vzero, 0x20,t0
    sqv vzero, 0x30,t0
    jal DMAWaitIdle
    sqv vzero, 0x40,t0
    jal Add
    li s1, %lo(PIXELS)+2+80
    lw s0, 0(lines)
    addi lines, 16
    addi unread, -1
    jal Load
    addi s0, LIGHT_BELOW*LIGHT_STRIDE
1:  jr back
    nop
Upper:
    b Half
    move back, ra
    .endfunc
