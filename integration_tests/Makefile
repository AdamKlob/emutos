#
# Makefile for the EmuTOS integration tests
#
# This file is distributed under the GPL, version 2 or at your
# option any later version.  See doc/license.txt for details.
#
# Builds one test binary per subsystem plus a master runner, so that
# each program stays small (well below the 4 MB RAM budget) and can be
# run individually:
#
#   T_BIOS.TOS    BIOS tests
#   T_XBIOS.TOS   XBIOS tests
#   T_GEMDOS.TOS  GEMDOS tests
#   T_LINEA.TOS   Line-A tests
#   T_VT52.TOS    VT-52 console tests
#   T_XHDI.TOS    XHDI hard disk driver interface tests
#   T_VDI.PRG     VDI tests (GEM application)
#   T_AES.PRG     AES tests (GEM application)
#   RUNTESTS.PRG  runs all of the above in sequence
#   BOOTCHK.PRG   boot verification for the AUTO folder of a bootable
#                 hard disk image (used by the Hatari-only boot tests)
#
# Requirements: the m68k-atari-mint cross toolchain (GCC + MiNTLib +
# GEMlib), e.g. from Vincent Riviere's packages.
#
# Targets:
#   make            build all test binaries for 68000 (they also run
#                   unmodified on 68020/030/040/060 machines and on
#                   every emulator)
#   make firebee    additionally build ColdFire V4e binaries into
#                   build-firebee/ for EmuTOS on the FireBee
#   make clean      remove all build products
#

CROSS   = m68k-atari-mint-
CC      = $(CROSS)gcc

# Plain 68000 code: runs unmodified on ST, STe, Mega STe, TT, Falcon
# and all emulators.
CFLAGS  = -O2 -fomit-frame-pointer -Wall -Wextra -std=gnu99 -Icommon
LDFLAGS = -s

BUILD   = build

COMMON_SRC = common/testfw.c common/sysinfo.c
COMMON_ASM = common/natfeat.S common/xhdicall.S

CONSOLE_PROGS = $(BUILD)/T_BIOS.TOS $(BUILD)/T_XBIOS.TOS \
                $(BUILD)/T_GEMDOS.TOS $(BUILD)/T_LINEA.TOS \
                $(BUILD)/T_VT52.TOS $(BUILD)/T_XHDI.TOS
GEM_PROGS     = $(BUILD)/T_VDI.PRG $(BUILD)/T_AES.PRG
RUNNER        = $(BUILD)/RUNTESTS.PRG
BOOTCHK       = $(BUILD)/BOOTCHK.PRG

PROGS = $(CONSOLE_PROGS) $(GEM_PROGS) $(RUNNER) $(BOOTCHK)

COMMON_OBJS = $(BUILD)/testfw.o $(BUILD)/sysinfo.o $(BUILD)/natfeat.o \
              $(BUILD)/xhdicall.o

all: $(PROGS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: common/%.c common/testfw.h | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: common/%.S | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: tests/%.c common/testfw.h | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/T_BIOS.TOS: $(BUILD)/t_bios.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_XBIOS.TOS: $(BUILD)/t_xbios.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_GEMDOS.TOS: $(BUILD)/t_gemdos.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_LINEA.TOS: $(BUILD)/t_linea.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_VT52.TOS: $(BUILD)/t_vt52.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_XHDI.TOS: $(BUILD)/t_xhdi.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/BOOTCHK.PRG: $(BUILD)/bootchk.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/T_VDI.PRG: $(BUILD)/t_vdi.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ -lgem

$(BUILD)/T_AES.PRG: $(BUILD)/t_aes.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ -lgem

$(BUILD)/RUNTESTS.PRG: $(BUILD)/runtests.o $(COMMON_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

# ---------------------------------------------------------------------
# FireBee (ColdFire V4e) build: EmuTOS on the FireBee executes native
# ColdFire code, so plain 68000 binaries cannot be used there.  The
# 68k-only assembler module natfeat.S is compiled out for ColdFire
# (see the C stubs in sysinfo.c); Hatari cannot emulate the FireBee,
# these binaries are for real hardware only.
# ---------------------------------------------------------------------
firebee:
	$(MAKE) all BUILD=build-firebee CFLAGS="$(CFLAGS) -mcpu=5475"

clean:
	rm -rf $(BUILD) build-firebee

.PHONY: all clean firebee
