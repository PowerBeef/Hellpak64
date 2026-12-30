# SPDX-License-Identifier: GPL-2.0-or-later
# Sound mixing on the RSP: adds one stretch of one voice to the block that is
# being mixed. fdmix.c sends the stretches and says where each one belongs.
#
# The resampling loop is the one of the RDK mixer (rsp_mixer.S by Giovanni
# Bajo, released into the public domain). What differs:
#
# - A command covers any run of eight-sample groups within the block. The
#   original always starts at the beginning, so a change to one voice cuts all
#   voices there and every one of them is sent again.
# - Groups never leave that grid. When the sample window runs out in the middle
#   of a group, the group is done again with its finished lanes parked, so a
#   stretch never writes past its end into the next.
# - 8-bit samples are unsigned, as they come in a Doom sound. They are played
#   straight from the cached lump.
# - Mono PCM is all there is. Compressed and stereo waveforms are left out.
#include <rsp_queue.inc>

.set noreorder
.set at

# Keep these in sync with fdmix.c.
#define BLOCK_SAMPLES             512
#define FLAG_16BIT                (1<<16)
#define FLAG_CLEAR                (1<<17)
#define WAVEFORM_POS_FRAC_BITS    12

# A window of samples is fetched at a time. It may reach SAMPLE_OVERREAD bytes
# past the end of the waveform, where the CPU guarantees something to read: the
# start of the loop, or silence.
#define SAMPLE_OVERREAD           64
#define SAMPLE_CACHE_SAMPLES      160

# Entering the loop costs one pass over the group before the first, which only
# adds zero, but does read and write it.
#define ACCUM_CLEAR_BLOCKS        ((BLOCK_SAMPLES * 4) / 64)

	# $v00 is zero, except in the mixing loop, which borrows it as the lower
	# bound of the volume (see v_vlo) and reloads it on every way out.
	#define v_zero        $v00
	#define v_const1      $v31

	# k_minusone: integer minus one. vmudh by it negates a vector.
	# k_half:  0.5 as a 0.16 unsigned fraction, and the sign bit.
	# k_one:   integer one. vmudh by it loads the accumulator unshifted.
	#define k_minusone    v_const1.e1
	#define k_half        v_const1.e3
	#define k_one         v_const1.e4

	.data

	RSPQ_BeginOverlayHeader
		RSPQ_DefineCommand FDMix_Voice,       36		# 0x0
		RSPQ_DefineCommand FDMix_Finish,      16		# 0x1
	RSPQ_EndOverlayHeader

	.align 4
VCONST_1:
	.half 0x7FFF
	.half -1          # integer minus one
	.half 0
	.half 0x8000      # 0.5 fixed 0.16
	.half 1           # integer one
	.half 8
	.half 0, 0

	# Lane -> output sample mapping used by the resampler. The eight results
	# come out interleaved this way so that the .q0/.q1 swizzles feed the
	# LRLRLRLR layout of ACCUM without any further shuffling.
	.align 4
PERM8:
	.half 0, 4, 1, 5, 2, 6, 3, 7

	# Position of each ACCUM slot of a quad within the four samples the
	# ramp walks between two of its steps, as a 0.16 fraction.
	.align 4
VSTAGGER:
	.half 0, 0, 0x4000, 0x4000, 0x8000, 0x8000, 0xC000, 0xC000

	RSPQ_EmptySavedState

	.bss

	# The block being mixed, stereo int16. All the commands of a block are
	# enqueued in one high priority burst of this overlay, so nothing else
	# can touch it until it is written out.
	.align 4
ACCUM_PRE:                .dcb.w (8 * 2)
ACCUM:                    .dcb.w (BLOCK_SAMPLES * 2)

	# Samples fetched for resampling, as int16. 8-bit waveforms are fetched
	# into the upper half and widened in place. The window is followed by
	# four zero samples: lanes that must not be heard read those.
	.align 4
DMEM_SAMPLE_CACHE:        .dcb.b SAMPLE_CACHE_SAMPLES * 2
DMEM_SAMPLE_CACHE_ZERO:   .dcb.b 16

	# Lower bound of the volume clamp, reloaded from here on the way into the
	# loop (see MonoPrime).
	.align 4
DMEM_VLO:                 .dcb.b 16

	# Tap addresses of a group, and the scratch used to transpose its taps.
	.align 4
DMEM_ADDRS:               .dcb.b 16
	.align 4
DMEM_TRANSPOSE:           .dcb.b 128

	# Block number for the CPU, twice, since a DMA moves 8 bytes.
	.align 3
BLOCK_MARKER:             .long  0, 0

	.align 2
CH_VOL:                   .long  0
CH_16BIT:                 .long  0
# Step per output sample: fraction as 0.16, plus whole samples.
CH_STEPF:                 .half  0
CH_STEPI:                 .half  0

	.text

###############################################################
# FDMix_Voice - resample a stretch of one voice and add it to the block
#
#   a0: [ovl+cmd:8][clear:1 << 17][16-bit:1 << 16][first group:8][groups:8]
#   a1: [lvol:16][rvol:16]        volume at the start
#   a2: pos   (bytes, WAVEFORM_POS_FRAC_BITS)
#   a3: step
#   +16: len
#   +20: loop_len
#   +24: ptr
#   +28: [dlvol:16][drvol:16]     volume ramp, per 4 samples
#   +32: [tlvol:16][trvol:16]     volume the ramp stops at
###############################################################

	#define ticks          t3
	#define wv_pos         t4
	#define wv_step        t5
	#define wv_len         t6
	#define wv_loop_len    t7
	#define wv_addr        t8
	#define wv_step_8x     t2
	#define acc_ptr        s8

	# Volumes, as [L,R,L,R,L,R,L,R] to match the ACCUM layout.
	#
	# The ramp moves once per output sample, so the eight samples a group
	# emits are mixed with eight different volumes. Two vectors carry them:
	# v_xvol the four samples ACCUM's first quad holds, v_xvol4 the four of
	# the second one, four samples further along the ramp. Both are built
	# already staggered (lane k of v_xvol is k quarters of a half-group step
	# above the volume the round starts at) and both advance by a whole
	# group at a time, which is what the loop needs the step for.
	#
	# The step itself is not kept anywhere: it is the difference between the
	# two vectors, which the loop subtracts back out of them. That is what
	# leaves a register for the second vector, and it is also what makes the
	# landing come out right, since the difference of two clamped vectors is
	# what is left of the step and goes to zero as the ramp lands.
	#
	# The ramp is a slope and nothing else: what stops it on the value the
	# CPU asked for is the clamp to [v_vlo, v_vhi], the two ends of the round
	# sorted, which is also why a round never has to be cut short at the
	# point a ramp lands. With no ramp running the two bounds coincide and
	# the clamp simply holds the volume.
	#
	#define v_xvol         $v24
	#define v_xvol4        $v30
	#define v_vhi          $v25
	#define v_vlo          v_zero

	# Resampler state, live across MonoLoop iterations:
	#   v_frac  fraction of the sample position, 0.16 unsigned
	#   v_idx   DMEM index of tap y0, in units of 2 bytes
	#   v_kmono broadcast scalars of the loop, see k_* below
	#define v_frac         $v26
	#define v_idx          $v27
	#define v_kmono        $v29
	# k_limit   first tap address that would read past the cache
	# k_zaddr   address of the window of four zero samples
	# k_step8f  8-sample step, fractional part
	# k_step8i  8-sample step, whole samples
	# k_addrmul bytes per v_idx unit
	#define k_limit        v_kmono.e0
	#define k_zaddr        v_kmono.e1
	#define k_step8f       v_kmono.e2
	#define k_step8i       v_kmono.e3
	#define k_addrmul      v_kmono.e5

	# Registers of one MonoLoop iteration. The powers of x are the only
	# values that must survive from one iteration to the next (they are
	# computed for the group that the next iteration interpolates), so they
	# are kept away from $v08-$v23, which the gather and the transpose
	# rewrite wholesale.
	#
	# The taps sit in the transpose destination bank (v16-v23): after the
	# gather + transpose, y0..y3 of the plane being mixed are in v16..v19.
	# Negated taps live in v20..v23 (the half of the bank the 4-tap gather
	# leaves unused).
	#define v_x2           $v01
	#define v_x05          $v02
	#define v_x205         $v03
	#define v_x3           $v04
	#define v_x305         $v05
	#define v_res          $v06
	#define v_acc0         $v07
	#define v_acc1         $v28
	#define v_addr         $v07     /* dead by the time v_acc0 is loaded */
	#define v_tmp          $v15     /* vlt result, only VCC is of interest */
	#define v_live         $v08     /* only between MonoRefill and MonoPrime */
	#define v_y0           $v16
	#define v_y1           $v17
	#define v_y2           $v18
	#define v_y3           $v19
	#define v_y0n          $v20
	#define v_y1n          $v21
	#define v_y2n          $v22
	#define v_y3n          $v23
	#define v_cnt          $v20
	# Half-group step of the ramp, the difference of the two volume vectors.
	# The loop rebuilds it every iteration in the register y0 is read out of,
	# which the transpose only rewrites at the top of the next one; the paths
	# around the loop rebuild it in one of the free gather registers.
	#define v_diff         $v16
	#define v_diffc        $v20

	#define addr_ptr       v0
	#define tr_ptr         a0
	#define bps            a1
	#define cache_half     a2
	#define frac_shift     a3
	#define mask           v1        /* mask of the group being mixed */
	#define k_ff           s5
	#define partial        t9        /* < 0 once a group has been rejected */
	#define done           k1        /* lanes of the first group that were
	                                    mixed from the previous window */

	.func FDMix_Voice
FDMix_Voice:
	andi ticks, a0, 0x7F
	sll ticks, 3
	srl t0, a0, 8
	andi t0, 0x3F
	sll t0, 5
	addi acc_ptr, t0, %lo(ACCUM)
	li t0, FLAG_16BIT
	and t0, a0
	sw t0, %lo(CH_16BIT)

	li t0, %lo(VCONST_1)
	lqv v_const1, 0,t0
	vxor v_zero, v_zero, v_zero

	# The first command of a block starts from silence.
	li t0, FLAG_CLEAR
	and t0, a0
	bnez t0, FDMix_Clear
	li ra, FDMix_VoiceClean
FDMix_VoiceClean:

	# Splat the volume to start with, the one to end on and the step between
	# two of its points into [L,R,L,R,L,R,L,R] vectors.
	li s0, %lo(RSPQ_SCRATCH_MEM)
	lw t2, CMD_ADDR(0x20, 0x24)
	sw a1, 0x00(s0)
	sw a1, 0x04(s0)
	sw a1, 0x08(s0)
	sw a1, 0x0C(s0)
	lqv v_xvol, 0x00,s0
	sw t2, 0x00(s0)
	sw t2, 0x04(s0)
	sw t2, 0x08(s0)
	sw t2, 0x0C(s0)
	lqv v_vhi, 0x00,s0
	lw t1, CMD_ADDR(0x1C, 0x24)
	sw t1, 0x00(s0)
	sw t1, 0x04(s0)
	sw t1, 0x08(s0)
	sw t1, 0x0C(s0)
	lqv v_diffc, 0x00,s0

	# Sort the two ends into the bounds the mixing loop clamps to. v_vlo
	# lands in the zero vector, so it is also stashed.
	vlt v_vlo, v_xvol, v_vhi
	vge v_vhi, v_xvol, v_vhi
	li s0, %lo(DMEM_VLO)
	sqv v_vlo, 0x00,s0

	# Stagger the two volume vectors: the four samples of a quad are a
	# quarter of a step apart, and the second quad is a whole step past the
	# first one.
	li s0, %lo(VSTAGGER)
	lqv $v08, 0x00,s0
	vmudm $v08, v_diffc, $v08
	vadd v_xvol, v_xvol, $v08
	vadd v_xvol4, v_xvol, v_diffc

	move wv_pos, a2
	move wv_step, a3
	lw wv_len, CMD_ADDR(0x10, 0x24)
	lw wv_loop_len, CMD_ADDR(0x14, 0x24)
	lw wv_addr, CMD_ADDR(0x18, 0x24)

	# Eight output samples are produced per iteration, one per vector lane.
	# Lane k carries output sample PERM8[k] = [0,4,1,5,2,6,3,7], so that the
	# .q0/.q1 swizzles of the interpolated vector line up with the LRLRLRLR
	# layout of ACCUM without any further shuffling.
	#
	# The sample position is split across two vectors: v_frac holds the
	# fraction as 0.16 and v_idx the DMEM index of the first tap, in units
	# of 2 bytes. Advancing eight samples is then vaddc+vadd, because the
	# carry out of the fraction is exactly the carry into the sample index.
	#
	# With taps y0..y3 and x the fraction, the spline is evaluated in the
	# central interval, between y1 and y2:
	#
	#   out = y1 + x*(y2-y0)/2
	#            + x^2*(y0 - 5*y1/2 + 2*y2 - y3/2)
	#            + x^3*(-y0/2 + 3*y1/2 - 3*y2/2 + y3/2)
	#
	# so the output lags the nominal position by one sample. That keeps the
	# tap window at [pos, pos+3] and no sample before pos is ever needed —
	# which matters because the sample cache is DMA'd starting exactly at
	# pos, and for a streamed waveform the samples before it may no longer
	# be in RDRAM.
	#
	# Lanes whose tap window runs past the end of the cache are parked on a
	# window of four zero samples: they interpolate to silence and leave ACCUM
	# untouched. They are always the last ones in output order. The whole
	# group is given back, and done again after the next fetch with the lanes
	# that were heard parked instead.
	#
	# The loop is software pipelined over two stages: each iteration gathers
	# the taps of one group while interpolating and mixing the group gathered
	# by the previous one. The powers of x and the mask of accepted lanes are
	# computed one iteration ahead of the group they belong to, and the loop
	# has to be entered through MonoPrime, which fills the first stage.

MonoSetup:
	#   bps           log2(bytes per sample) in the source waveform
	#   cache_half    DMEM address of the int16 cache, in units of 2 bytes
	#   frac_shift    left shift turning wv_pos into a 0.16 unit fraction
	lw bps, %lo(CH_16BIT)
	srl bps, 16
	li cache_half, %lo(DMEM_SAMPLE_CACHE)
	li t1, %lo(DMEM_SAMPLE_CACHE_ZERO)
	li frac_shift, 4
	sub frac_shift, bps

	# The window of zero samples sits right after the cache, so it also fails
	# the "tap window inside the cache" test.
	sw zero, 0(t1)
	sw zero, 4(t1)
	sw zero, 8(t1)
	sw zero, 12(t1)

	# Assemble the loop scalars in DMEM and splat them in one load. k_limit
	# depends on the size of each transfer, so it is filled in by
	# MonoDmaFetch before the loop ever runs.
	li s0, %lo(RSPQ_SCRATCH_MEM)
	sh t1, 0x02(s0)                          # k_zaddr
	li t1, 2
	sh t1, 0x0A(s0)                          # k_addrmul
	srl cache_half, 1                        # byte address -> DMEM index
	sll t2, wv_step, 3
	sllv t0, t2, frac_shift
	sh t0, 0x04(s0)                          # k_step8f
	srl t0, t2, WAVEFORM_POS_FRAC_BITS
	srlv t0, t0, bps
	sh t0, 0x06(s0)                          # k_step8i
	# Same split for one sample, needed to seed the eight lanes.
	sllv t0, wv_step, frac_shift
	sh t0, %lo(CH_STEPF)
	srl t0, wv_step, WAVEFORM_POS_FRAC_BITS
	srlv t0, t0, bps
	sh t0, %lo(CH_STEPI)
	lqv v_kmono, 0x00,s0

	li addr_ptr, %lo(DMEM_ADDRS)
	li tr_ptr, %lo(DMEM_TRANSPOSE)
	li k_ff, 0xFF
	li done, 0

	# wv_pos is the position of the first sample that is still to be mixed.
MonoWaveStart:
	bltu wv_pos, wv_len, MonoDmaFetch
	nop
	beqz wv_loop_len, FDMix_VoiceDone
	nop
	j MonoWaveStart
	sub wv_pos, wv_loop_len

MonoDmaFetch:
	# Fetch as many samples as fit the window, unless the transfer would end
	# further than SAMPLE_OVERREAD bytes past the end of the waveform.
	srl s2, wv_pos, WAVEFORM_POS_FRAC_BITS   # byte offset of the position
	srl s1, wv_len, WAVEFORM_POS_FRAC_BITS
	sub s1, s2                               # bytes left in the waveform,
	addi s1, SAMPLE_OVERREAD                 #   plus the guaranteed overread
	li t0, SAMPLE_CACHE_SAMPLES
	sllv t0, t0, bps                         # ...as a transfer size
	sltu s3, s1, t0
	beqz s3, 1f
	nop
	move t0, s1
1:
	# The tap window of the last accepted lane must stay within the samples
	# that were really fetched.
	srlv t1, t0, bps
	sll t1, 1
	sll s3, cache_half, 1                    # cache base, back to a byte address
	add t1, s3
	addi t1, -3*2                            # y3 must stay inside the cache
	mtc2 t1, k_limit

	# 8-bit waveforms are DMA'd into the upper half of the window and
	# widened downwards into the whole of it.
	add s0, s2, wv_addr
	li s4, %lo(DMEM_SAMPLE_CACHE)
	bnez bps, 1f
	andi s2, s0, 7                           # DMA rounds down to 8 bytes
	addi s4, SAMPLE_CACHE_SAMPLES            # = half of the window, in bytes
1:	jal DMAIn
	addi t0, -1                              # = DMA_SIZE(t0, 1)
	sll wv_step_8x, wv_step, 3               # DMAExec clobbers t2

	# Widen the 8-bit cache to int16: lpv shifts each byte into the high half
	# of a lane, and flipping the top bit makes it signed. The first half is
	# widened first, so that its source (which is the second half of the
	# destination) is read before being overwritten.
	bnez bps, MonoRefill
	li s1, %lo(DMEM_SAMPLE_CACHE+SAMPLE_CACHE_SAMPLES)
	li s3, %lo(DMEM_SAMPLE_CACHE)
	lpv $v08, 0x00,s1
	lpv $v09, 0x08,s1
	lpv $v10, 0x10,s1
	lpv $v11, 0x18,s1
	lpv $v12, 0x20,s1
	lpv $v13, 0x28,s1
	lpv $v14, 0x30,s1
	lpv $v15, 0x38,s1
	vxor $v08, $v08, k_half
	vxor $v09, $v09, k_half
	vxor $v10, $v10, k_half
	vxor $v11, $v11, k_half
	vxor $v12, $v12, k_half
	vxor $v13, $v13, k_half
	vxor $v14, $v14, k_half
	vxor $v15, $v15, k_half
	sqv $v08, 0x00,s3
	sqv $v09, 0x10,s3
	sqv $v10, 0x20,s3
	sqv $v11, 0x30,s3
	sqv $v12, 0x40,s3
	sqv $v13, 0x50,s3
	sqv $v14, 0x60,s3
	sqv $v15, 0x70,s3
	lpv $v08, 0x40,s1
	lpv $v09, 0x48,s1
	vxor $v08, $v08, k_half
	vxor $v09, $v09, k_half
	sqv $v08, 0x80,s3
	sqv $v09, 0x90,s3
	lpv $v08, 0x50,s1
	lpv $v09, 0x58,s1
	lpv $v10, 0x60,s1
	lpv $v11, 0x68,s1
	lpv $v12, 0x70,s1
	lpv $v13, 0x78,s1
	lpv $v14, 0x80,s1
	lpv $v15, 0x88,s1
	vxor $v08, $v08, k_half
	vxor $v09, $v09, k_half
	vxor $v10, $v10, k_half
	vxor $v11, $v11, k_half
	vxor $v12, $v12, k_half
	vxor $v13, $v13, k_half
	vxor $v14, $v14, k_half
	vxor $v15, $v15, k_half
	sqv $v08, 0x00,s1
	sqv $v09, 0x10,s1
	sqv $v10, 0x20,s1
	sqv $v11, 0x30,s1
	sqv $v12, 0x40,s1
	sqv $v13, 0x50,s1
	sqv $v14, 0x60,s1
	sqv $v15, 0x70,s1
	lpv $v08, 0x90,s1
	lpv $v09, 0x98,s1
	vxor $v08, $v08, k_half
	vxor $v09, $v09, k_half
	sqv $v08, 0x80,s1
	sqv $v09, 0x90,s1

MonoRefill:
	# Seed the eight lanes: lane k plays output sample PERM8[k] of the group,
	# and the group starts "done" samples before wv_pos. The whole-sample
	# carry of the product comes out of the accumulator, hence the vmudn/vsar
	# pair.
	#
	# The splat below needs the zero vector as its vs, so take $v00 back
	# from the volume clamp; MonoPrime reloads the bound before the loop.
	vxor v_zero, v_zero, v_zero
	li t1, %lo(PERM8)
	lh t0, %lo(CH_STEPF)
	lh s0, %lo(CH_STEPI)
	lqv $v16, 0x00,t1
	mtc2 done, $v21.e1
	srlv s1, s2, bps                         # DMA misalignment -> samples
	mtc2 t0, $v21.e0
	add s1, cache_half
	vsub $v16, $v16, $v21.e1
	sllv t0, wv_pos, frac_shift              # fraction of wv_pos, 0.16
	mtc2 s0, $v22.e0
	mtc2 s1, $v23.e0
	# vmudn reads vs unsigned, so the step fraction must be the one splatted
	# into a full vector: it is a 0.16 value and can have bit 15 set. The
	# lane offset is signed.
	vor   $v18, v_zero, $v21.e0
	mtc2 t0, $v20.e0
	vmudn v_frac, $v18, $v16                 # offset*step: fraction...
	vsar  $v17, COP2_ACC_MD                  # ...and whole samples
	vmudh v_idx, $v16, $v22.e0
	vxor  $v19, $v19, $v19                   # the priming pass mixes zeros
	vlt   v_tmp, $v16, v_zero                # lanes already heard
	vmrg  v_live, v_zero, k_minusone
	vxor  $v18, $v18, $v18
	vaddc v_frac, v_frac, $v20.e0
	vadd  v_idx, v_idx, $v17                 # + carry out of the fraction
	vxor  $v17, $v17, $v17
	vxor  $v16, $v16, $v16
	vadd  v_idx, v_idx, $v23.e0

	# From here on wv_pos follows the start of the group.
	beqz done, MonoPrime
	move t0, done
1:	addi t0, -1
	bnez t0, 1b
	sub wv_pos, wv_step

MonoPrime:
	# Fill the first stage of the pipeline: gather the first group of the
	# new cache without mixing anything. This is the first half of the loop
	# body, minus the transpose read-back, and it is lent the group of ACCUM
	# slots that the loop advances past at its end. The zero taps make the
	# pass it makes over them add nothing.
	#
	# It also runs the tail of the body, which is where the ramp advances,
	# so the group it advances by has to be given back first: a pair one
	# group behind is what the tail turns back into the pair it was handed.
	# Only the first vector is rewound, the second one is rebuilt from it,
	# because the two ends of the ramp are a step apart and that step is all
	# the loop has to go on. This is the one place the ramp leaves the range
	# it spans, so the rewind can saturate: a round that starts at a volume
	# less than a group below the top of the fx15 range (a fade-out from
	# full volume) begins a fraction of a group in instead. Rebuilding the
	# second vector is what keeps the step exact when that happens; the
	# starting volume is off by whatever was clipped, which is a hair of the
	# ramp unless it is steep enough to cover the range in a few groups. Only
	# the round a ramp starts in can be in that position — every later one
	# starts from a volume the ramp has already passed through.
	#
	# It is also the one way into the loop, so this is where the lower bound
	# of the volume clamp gets its register back from the zero vector.
	li    t0, %lo(DMEM_VLO)
	vsub  v_diffc, v_xvol4, v_xvol
	lqv   v_vlo, 0x00,t0
	vsub  v_xvol,  v_xvol,  v_diffc
	vsub  v_xvol,  v_xvol,  v_diffc
	vadd  v_xvol4, v_xvol,  v_diffc
	vmudn v_addr, v_idx,  k_addrmul          # v_idx units -> byte address
	li    mask, 0xFF                         # nothing to give back yet
	addi  acc_ptr, -8*4
	# Lanes already heard lie before the window, so they pass this test.
	vlt   v_tmp,  v_addr, k_limit
	vmrg  v_addr, v_addr, k_zaddr
	# Park them too. VCC must survive, which leaves plain logic.
	vand  v_addr, v_addr, v_live
	vnor  v_live, v_live, v_live
	vand  v_live, v_live, k_zaddr
	vor   v_addr, v_addr, v_live
	j     MonoLoopGather
	sqv   v_addr, 0x00,addr_ptr

	.balign 8
MonoLoop:
	# About 50 cycles per group of eight output samples.
	#
	# The byte addresses of the group being gathered were multiplied out of
	# v_idx at the bottom of the previous iteration.
	#
	# Read back the taps gathered by the previous iteration, one tap of all
	# eight output samples per register, while the DMEM addresses of the
	# group gathered by this one are computed. Lanes whose 4-tap window is
	# not fully inside the cache are parked on the zero window; VCC records
	# the survivors and is left untouched until the bottom of the body,
	# where it becomes the mask of the group the next iteration will mix.
	#
	# The eight ltv leave the SU no room for anything else, so this is where
	# the vector operations that depend on neither the taps nor the powers
	# of x are parked: the whole volume clamp. The two volume vectors were
	# advanced by one group at the bottom of the previous iteration, and
	# pinning them to the ends of the ramp is what is left before the vmacf
	# reads them. It has to happen here and nowhere else, because a compare
	# writes VCC and the vlt below owns it all the way down to the cfc2.
	# The clamps also clear VCO, which nothing between here and the vaddc at
	# the bottom of the body relies on.
	vge   v_xvol,  v_xvol,  v_vlo;           ltv $v16.e0, 0x00,tr_ptr
	vlt   v_xvol,  v_xvol,  v_vhi;           ltv $v16.e7, 0x10,tr_ptr
	vge   v_xvol4, v_xvol4, v_vlo;           ltv $v16.e6, 0x20,tr_ptr
	vlt   v_xvol4, v_xvol4, v_vhi;           ltv $v16.e5, 0x30,tr_ptr
	vlt   v_tmp,  v_addr, k_limit;           ltv $v16.e4, 0x40,tr_ptr
	vmrg  v_addr, v_addr, k_zaddr;           ltv $v16.e3, 0x50,tr_ptr
	                                         ltv $v16.e2, 0x60,tr_ptr
	                                         ltv $v16.e1, 0x70,tr_ptr
	                                         add wv_pos, wv_step_8x
	                                         addi ticks, -8
	                                         sqv v_addr, 0x00,addr_ptr

MonoLoopGather:
	# Negated taps: the coefficients are fed to the accumulator one unit    # Gather the taps of each of
	# at a time (vmadm saturates its output but not the accumulator), so    # the eight output samples of
	# the subtractions of the polynomial are done on the taps instead.      # the next group.
	# They are multiplies by minus one, and not subtractions from zero,
	# because the zero vector is on loan to the volume clamp for the whole
	# of the loop (see v_vlo). Both saturate the same way.
	vmudh v_y0n, v_y0, k_minusone;           lhu s0, 0x00(addr_ptr)
	vmudh v_y1n, v_y1, k_minusone;           lhu s1, 0x02(addr_ptr)
	vmudh v_y2n, v_y2, k_minusone;           lhu s2, 0x04(addr_ptr)
	vmudh v_y3n, v_y3, k_minusone;           lhu s3, 0x06(addr_ptr)
	vmudh v_res, v_y1,  k_one;               lhu s4, 0x08(addr_ptr)     # y1
	vmadm v_res, v_y2,  v_x05;               lhu s6, 0x0A(addr_ptr)     # + x * (y2 - y0)/2
	vmadm v_res, v_y0n, v_x05;               lhu s7, 0x0C(addr_ptr)
	vmadm v_res, v_y0,  v_x2;                lhu t0, 0x0E(addr_ptr)     # + x^2 * (y0 - 5*y1/2
	vmadm v_res, v_y1n, v_x2;                ldv $v08, 0x00,s0          #          + 2*y2 - y3/2)
	vmadm v_res, v_y1n, v_x2;                ldv $v09, 0x00,s1
	vmadm v_res, v_y1n, v_x205;              ldv $v10, 0x00,s2
	vmadm v_res, v_y2,  v_x2;                ldv $v11, 0x00,s3
	vmadm v_res, v_y2,  v_x2;                ldv $v12, 0x00,s4
	vmadm v_res, v_y3n, v_x205;              ldv $v13, 0x00,s6
	vmadm v_res, v_y0n, v_x305;              ldv $v14, 0x00,s7          # + x^3 * (-y0/2 + 3*y1/2
	vmadm v_res, v_y1,  v_x3;                ldv $v15, 0x00,t0          #          - 3*y2/2 + y3/2)

	# ACCUM is accumulated in place.
	vmadm v_res, v_y1,  v_x305;              lqv v_acc0, 0x00,acc_ptr
	vmadm v_res, v_y2n, v_x3;
	vmadm v_res, v_y2n, v_x305;              lqv v_acc1, 0x10,acc_ptr
	vmadm v_res, v_y3,  v_x305;

	# One test for both exits: the ticks left, forced negative if any lane
	# of the group just mixed was rejected. It is computed here, and not at
	# the bottom, because a store stalls when it lands exactly two cycles
	# after a load: these two are what keeps the stv block clear of the
	# vector loads above.
	vmudl v_x05,  v_frac, k_half;            sub partial, mask, k_ff    # powers of x of the group being
	vmudl v_x2,   v_frac, v_frac;            or s0, partial, ticks      #   gathered, for the next iteration

	# .q0/.q1 duplicate each result into the L and R slot of one ACCUM      # ...and spill them, so that they
	# entry, so the interleaved volume vector applies both gains at once.   # can be read back transposed.
	# Each quad has its own vector, four samples of ramp apart.
	vmudh v_acc0, v_acc0, k_one;             stv $v08.e0, 0x00,tr_ptr
	vmacf v_acc0, v_xvol,  v_res.q0;         stv $v08.e1, 0x10,tr_ptr
	vmudh v_acc1, v_acc1, k_one;             stv $v08.e2, 0x20,tr_ptr
	vmacf v_acc1, v_xvol4, v_res.q1;         stv $v08.e3, 0x30,tr_ptr
	vmudl v_x305, v_x2,   v_x05;             stv $v08.e4, 0x40,tr_ptr   # x^3/2 = x^2 * (x/2)
	vmudl v_x3,   v_x2,   v_frac;            stv $v08.e5, 0x50,tr_ptr   # x^3
	vaddc v_frac, v_frac, k_step8f;          stv $v08.e6, 0x60,tr_ptr   # advance the eight positions:
	vadd  v_idx,  v_idx,  k_step8i;          stv $v08.e7, 0x70,tr_ptr   #   the carry crosses over
	vmudl v_x205, v_x2,   k_half;            sqv v_acc0, 0x00,acc_ptr   # x^2/2
	# The volume of the group the next iteration mixes: one group further
	# along the ramp, which is two of the half-group steps the two vectors
	# are apart by. Walking them over each other that way is what keeps the
	# step out of a register of its own, and it costs nothing here, where
	# the SU is busy draining ACCUM. The clamp cannot follow them, because
	# the vlt/vmrg pair at the top owns VCC from there down to the cfc2
	# below: it runs at the top of the next iteration instead.
	#
	# y0 has been read out of v_diff for the last time by now, and the
	# transpose only writes it again at the top.
	vsub  v_diff,  v_xvol4, v_xvol;
	vadd  v_xvol,  v_xvol4, v_diff;          sqv v_acc1, 0x10,acc_ptr
	# Byte addresses of the group the next iteration gathers. v_addr shares
	# its register with v_acc0, which the stores above have just drained.
	vmudn v_addr, v_idx,  k_addrmul;

	# VCC still holds the verdict of the vlt at the top: read it only now
	# that "partial" has consumed the mask of the group just mixed. It is
	# also the one spot where the cfc2, which counts as both a load and a
	# store, has neither two cycles before nor after it.
	vadd  v_xvol4, v_xvol,  v_diff;          cfc2 mask, COP2_CTRL_VCC
	                                         bgtz s0, MonoLoop
	                                         addi acc_ptr, 8*4
	bltz partial, MonoPartial
	nop
	# fall through

FDMix_VoiceDone:
	j RSPQ_Loop
	nop

MonoPartial:
	# Some lanes ran out of samples. Give the whole group back, and do it again
	# once the cache has been refilled, with the lanes that were heard parked.
	# The ramp goes back with it. MonoPrime gives back one more group, for its
	# own pass over the tail of the body.
	vsub  $v09, v_xvol4, v_xvol
	vxor  v_zero, v_zero, v_zero
	addi t0, partial, 0xFF
	ctc2 t0, COP2_CTRL_VCC
	vmrg  v_cnt, v_zero, k_one               # 1 for each rejected lane
	vadd  v_cnt, v_cnt, v_cnt.q1
	vadd  v_cnt, v_cnt, v_cnt.h2
	vadd  v_cnt, v_cnt, v_cnt.e4
	vsub  v_xvol,  v_xvol, $v09
	mfc2  t0, v_cnt.e0
	vsub  v_xvol,  v_xvol, $v09
	addi ticks, 8
	li done, 8
	sub done, t0
	addi acc_ptr, -8*4
	vadd  v_xvol4, v_xvol, $v09
1:	addi t0, -1
	bnez t0, 1b
	sub wv_pos, wv_step
	j MonoWaveStart
	nop

	# Zero the block. Called at the start of a command, so everything but a0-a3
	# and the registers set there is free.
FDMix_Clear:
	li s4, %lo(ACCUM)
	li s3, ACCUM_CLEAR_BLOCKS - 1
1:	sqv v_zero, 0x00,s4
	sqv v_zero, 0x10,s4
	sqv v_zero, 0x20,s4
	sqv v_zero, 0x30,s4
	addi s4, 64
	bnez s3, 1b
	addi s3, -1
	jr ra
	nop
	.endfunc

###############################################################
# FDMix_Finish - write the block out, then tell the CPU which one it was
#
#   a0: [ovl+cmd:8][clear:1 << 17][samples:16]
#   a1: output
#   a2: block number
#   a3: where to put it
###############################################################

	.func FDMix_Finish
FDMix_Finish:
	vxor v_zero, v_zero, v_zero
	li t0, FLAG_CLEAR
	and t0, a0
	bnez t0, FDMix_Clear                     # nobody made a sound
	li ra, FDMix_FinishClean
FDMix_FinishClean:
	andi t0, a0, 0xFFFF
	sll t0, 2
	addi t0, -1
	move s0, a1
	jal DMAOut
	li s4, %lo(ACCUM)

	sw a2, %lo(BLOCK_MARKER) + 0
	sw a2, %lo(BLOCK_MARKER) + 4
	move s0, a3
	li s4, %lo(BLOCK_MARKER)
	jal DMAOut
	li t0, DMA_SIZE(8, 1)

	j RSPQ_Loop
	nop
	.endfunc
