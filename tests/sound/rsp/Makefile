# SPDX-License-Identifier: GPL-2.0-or-later
# Needs the RDK (source sdk/env.sh). Runs in both emulators: see check.sh.
BUILD_DIR=build
include $(N64_INST)/include/n64.mk
N64_ROM_TITLE="F64 SOUND TEST"
N64_ROM_SAVETYPE=flashram
N64_ROM_EXPANSIONPAK=required
all: sound-test.z64
.PHONY: all
OBJS=$(BUILD_DIR)/main.o $(BUILD_DIR)/rsp_fdmix.o
rsp_fdmix.S: ../../../engine/src/rsp_fdmix.S
	cp $< $@
$(BUILD_DIR)/sound-test.elf: $(OBJS)
-include $(OBJS:.o=.d)
