# BENCH=1 builds F64-bench.z64 with the phase timers that the ares and Gopher64
# benchmarks read. TEST=1 builds F64-test.z64, which runs fixed scenes and shows
# their timings on screen. The release image contains neither.
BENCH ?= 0
TEST ?= 0
ifeq ($(TEST),1)
ROM = F64-test
BUILD_DIR = build-test
CFLAGS += -DFD_TIMING -DFD_TEST
LDFLAGS += --wrap=fd_launch --wrap=fd_loop
else ifeq ($(BENCH),1)
ROM = F64-bench
BUILD_DIR = build-bench
CFLAGS += -DFD_TIMING -DFD_COUNTERS
else
ROM = F64
BUILD_DIR = build
endif
include $(N64_INST)/include/n64.mk
N64_LDFLAGS := $(subst -Tn64.ld,-T./f64.ld,$(N64_LDFLAGS))

# Symbol data records where the headers of inlined SDK functions were found.
# Give that folder a fixed name, or the ROM would differ with the SDK location.
N64_C_AND_CXX_FLAGS += -ffile-prefix-map=$(realpath $(N64_INST))=sdk -ffile-prefix-map=$(N64_INST)=sdk

N64_ROM_TITLE = "HELLPAK 64"
N64_ROM_EXPANSIONPAK = required
# FlashRAM: 128KB, a genuine N64 save type, so this works on real carts.
N64_ROM_SAVETYPE = flashram
N64_ROM_CONTROLLER1 = n64
N64_ROM_CONTROLLER2 = n64
N64_ROM_CONTROLLER3 = n64
N64_ROM_CONTROLLER4 = n64

DOOM_DIR = vendor/doom/linuxdoom-1.10

# Platform files we replace wholesale with the versions in src/, plus m_swap.c,
# whose byte-swap routines are compiled out on big-endian targets (see
# src/n64_compat.c).
DOOM_EXCLUDE = i_main.c i_video.c i_sound.c i_system.c i_net.c m_swap.c

DOOM_SRC = $(filter-out $(addprefix $(DOOM_DIR)/,$(DOOM_EXCLUDE)), \
                        $(wildcard $(DOOM_DIR)/*.c))
N64_SRC  = $(wildcard src/*.c)

SRC  = $(N64_SRC) $(DOOM_SRC)
OBJS = $(addprefix $(BUILD_DIR)/,$(SRC:.c=.o)) $(BUILD_DIR)/src/rsp_floors.o $(BUILD_DIR)/src/rsp_fdmix.o $(BUILD_DIR)/src/rsp_light.o $(BUILD_DIR)/src/rsp_walls.o

# The RSP programs. The SDK rule needs a folder name without a dash, so the test
# and benchmark builds take the objects of the release.
ifeq ($(BUILD_DIR),build)
RSPASFLAGS += -Isrc
build/src/rsp_floors.o: src/fdfloor_layout.h
build/src/rsp_light.o: src/fdlight_layout.h
build/src/rsp_walls.o: src/fdwall_layout.h
else
$(BUILD_DIR)/src/rsp_floors.o: src/rsp_floors.S src/fdfloor_layout.h
	@mkdir -p $(dir $@)
	$(MAKE) TEST=0 BENCH=0 build/src/rsp_floors.o
	cp build/src/rsp_floors.o $@
$(BUILD_DIR)/src/rsp_light.o: src/rsp_light.S src/fdlight_layout.h
	@mkdir -p $(dir $@)
	$(MAKE) TEST=0 BENCH=0 build/src/rsp_light.o
	cp build/src/rsp_light.o $@
$(BUILD_DIR)/src/rsp_walls.o: src/rsp_walls.S src/fdwall_layout.h
	@mkdir -p $(dir $@)
	$(MAKE) TEST=0 BENCH=0 build/src/rsp_walls.o
	cp build/src/rsp_walls.o $@
$(BUILD_DIR)/src/rsp_fdmix.o: src/rsp_fdmix.S
	@mkdir -p $(dir $@)
	$(MAKE) TEST=0 BENCH=0 build/src/rsp_fdmix.o
	cp build/src/rsp_fdmix.o $@
endif

# Lets tools/bench.sh build variants without editing n64_config.h.
CFLAGS += $(N64_EXTRA_CFLAGS)

CFLAGS += -I$(DOOM_DIR) -Isrc

# NORMALUNIX selects the portable code paths. LINUX is deliberately left
# undefined: it pulls in <values.h> and <alloca.h>, which newlib does not have.
CFLAGS += -DNORMALUNIX

# WAD data is little-endian and MIPS is not. m_swap.h keys the SHORT()/LONG()
# macros off this; without it every lump you read is byte-swapped garbage.
CFLAGS += -D__BIG_ENDIAN__

# Shims for the vendored tree that cannot be expressed as plain -D flags.
CFLAGS += -include n64_prefix.h

# 1997 C meets GCC 16. These have to land on N64_CFLAGS rather than CFLAGS:
# n64.mk appends N64_CFLAGS (which carries -Wall -Werror) *after* CFLAGS via a
# target-specific rule, so anything we put in CFLAGS is overridden.
#
# -Wno-error rather than -w: we still want to see what the old tree is doing,
# we just will not stop the build over style that predates the warnings.
N64_CFLAGS += -Wno-error
# Every variable gets a section of its own, so that f64.ld can place it, and
# functions start on instruction cache lines.
N64_CFLAGS += -fno-common -falign-functions=32 -fno-strict-aliasing
N64_CFLAGS += -Wno-implicit-function-declaration -Wno-implicit-int \
              -Wno-int-conversion -Wno-incompatible-pointer-types \
              -Wno-return-mismatch -Wno-builtin-declaration-mismatch \
              -Wno-discarded-qualifiers -Wno-misleading-indentation \
              -Wno-parentheses -Wno-unused-but-set-variable \
              -Wno-char-subscripts -Wno-sign-compare

# The SDK fills every local variable with a pattern first. The game keeps the
# plain rules of C.
N64_CFLAGS += -ftrivial-auto-var-init=uninitialized

# Integer FixedDiv in place of the vendored double-precision one.
# See src/n64_fixed.c.
LDFLAGS += --wrap=FixedDiv

# See power2 in src/fdmix.c.
LDFLAGS += --wrap=powf

.DEFAULT_GOAL := all
all: $(ROM).z64
filesystem/cart/render.fdi: filesystem/cart/games.fdp tools/fdindex.py
	python3 tools/fdindex.py $< $@
$(BUILD_DIR)/$(ROM).dfs: filesystem/cart/render.fdi $(shell find filesystem/cart -type f)
	@mkdir -p $(dir $@)
	$(N64_MKDFS) $@ filesystem/cart
$(BUILD_DIR)/$(ROM).elf: $(OBJS) f64.ld $(wildcard layout/*.ld)
$(ROM).z64: $(BUILD_DIR)/$(ROM).dfs $(BUILD_DIR)/$(ROM).elf
clean:
	rm -rf $(BUILD_DIR) $(ROM).z64
.PHONY: all clean
-include $(OBJS:.o=.d)
CFLAGS += -G0
$(BUILD_DIR)/$(DOOM_DIR)/r_%.o: CFLAGS += -DFD_RENDER_FAST -O3

$(BUILD_DIR)/src/fdwall.o: CFLAGS += -O3
$(BUILD_DIR)/src/fdsprite.o: CFLAGS += -O2

CFLAGS += -DFD_PROJECTION_CACHE

$(BUILD_DIR)/src/fdfx.o: CFLAGS += -O3

# Capture the SDK's completed controller reads without issuing extra transfers.
LDFLAGS += --wrap=joybus_exec_async

$(BUILD_DIR)/src/fdscene.o: CFLAGS += -O3 -DFD_RENDER_FAST

# The R4300's instruction cache is shared by traversal and draw setup.
# Limit cloning and unrolling in functions carrying several hot branches.
$(BUILD_DIR)/$(DOOM_DIR)/r_segs.o $(BUILD_DIR)/$(DOOM_DIR)/r_bsp.o $(BUILD_DIR)/src/fdwall.o: CFLAGS += -O2 -fno-unroll-loops

# Bound instruction-cache occupancy in the foreground pass.
$(BUILD_DIR)/$(DOOM_DIR)/r_things.o: CFLAGS += -O2 -fno-unroll-loops

# Floor and ceiling textures in 16 colors, generated offline. See tools/FDM3.md.
filesystem/cart/flats.fdm: filesystem/cart/games.fdp tools/fdmip.py tools/fdindex.py
	python3 tools/fdmip.py $< $@
$(BUILD_DIR)/$(ROM).dfs: filesystem/cart/flats.fdm

# Wall textures at three sizes. See tools/FDW3.md.
filesystem/cart/walls.fdw: filesystem/cart/games.fdp tools/fdwalls.py tools/fdindex.py
	python3 tools/fdwalls.py $< $@
$(BUILD_DIR)/$(ROM).dfs: filesystem/cart/walls.fdw

# Sound effects, unpacked. See tools/FDA1.md.
filesystem/cart/sounds.fda: filesystem/cart/games.fdp tools/fdsounds.py tools/fdindex.py
	python3 tools/fdsounds.py $< $@
$(BUILD_DIR)/$(ROM).dfs: filesystem/cart/sounds.fda

# Monsters, items, effects and weapons in three sizes. See tools/FDS1.md.
filesystem/cart/sprites.fds: filesystem/cart/games.fdp tools/fdsprites.py tools/fdindex.py
	python3 tools/fdsprites.py $< $@
$(BUILD_DIR)/$(ROM).dfs: filesystem/cart/sprites.fds

# Placement study: move the code or data behind the hot sections by a few
# bytes. Cache conflicts alone change timings by about 1%, so a comparison
# of two versions needs several placements of each. See tests/console.
ifneq ($(SHIFT_TEXT)$(SHIFT_DATA),)
LDFLAGS += --defsym=fd_shift_text=$(or $(SHIFT_TEXT),0) --defsym=fd_shift_data=$(or $(SHIFT_DATA),0)
endif

# Inline the same fixed-point multiply for collision and pellet traces.
$(BUILD_DIR)/$(DOOM_DIR)/p_maputl.o $(BUILD_DIR)/$(DOOM_DIR)/p_map.o: CFLAGS += -DFD_RENDER_FAST -O2 -fno-unroll-loops
