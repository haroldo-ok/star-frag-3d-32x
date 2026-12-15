# ---------------------------------------------------------------------------
# Star Frag 3D - Sega 32X edition
# Chilly Willy's Sega devkit (as shipped by viciious/32XDK, GCC 12.1)
#
#   make            rom/starfrag32x.32x
#   make assets     regenerate src/gen from assets_md/ (python3, Pillow, numpy)
#   make test       headless PicoDrive tests (tests/run_tests.py)
#   make host       desktop build of the game + renderer (tests/host_sim.c)
# ---------------------------------------------------------------------------
ifdef GENDEV
ROOTDIR = $(GENDEV)
else
ROOTDIR = /opt/toolchains/sega
endif

TARGET  ?= starfrag32x
TITLE   ?= STAR FRAG 3D 32X
LDSCRIPTSDIR = $(ROOTDIR)/ldscripts
SRCDIR  = src
MDDIR   = md
OBJDIR  = obj
DISTDIR = rom

SHPREFIX = $(ROOTDIR)/sh-elf/bin/sh-elf-
SHCC     = $(SHPREFIX)gcc
SHAS     = $(SHPREFIX)as
SHOBJC   = $(SHPREFIX)objcopy
SHSIZE   = $(SHPREFIX)size
SHLIBPATH = -L$(ROOTDIR)/sh-elf/lib -L$(ROOTDIR)/sh-elf/lib/gcc/sh-elf/12.1.0 -L$(ROOTDIR)/sh-elf/sh-elf/lib
SHINCPATH = -I$(SRCDIR) -I$(ROOTDIR)/sh-elf/include -I$(ROOTDIR)/sh-elf/sh-elf/include

SHBASE   = -m2 -mb -c -std=gnu11 -fomit-frame-pointer -ffreestanding -D__MARS__ -DMARS \
           -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
           -fno-common -ffunction-sections -fdata-sections
SHCCFLAGS = $(SHBASE) -O2 $(EXTRA_FLAGS)
# MMIO pollers and the IRQ-driven mixer: -O1 (as the noudar-32x port does)
SHHWFLAGS = $(SHBASE) -O1

SHLDFLAGS = -T $(LDSCRIPTSDIR)/mars.ld -Wl,-Map=$(OBJDIR)/output.map -nostdlib -Wl,--gc-sections
SHASFLAGS = --big
SHLIBS    = $(SHLIBPATH) -lc -lgcc -lgcc-Os-4-200 -lnosys

MDPREFIX  = $(ROOTDIR)/m68k-elf/bin/m68k-elf-
MDAS      = $(MDPREFIX)as
MDLD      = $(MDPREFIX)ld
MDLDFLAGS = -T $(LDSCRIPTSDIR)/md.ld --oformat binary
MDASFLAGS = -m68000 --register-prefix-optional

# sh2_crt0.o MUST be first: it carries the ROM header at offset 0
COBJS = $(OBJDIR)/hw.o $(OBJDIR)/sound.o $(OBJDIR)/render.o $(OBJDIR)/hud.o \
        $(OBJDIR)/game.o $(OBJDIR)/bot.o $(OBJDIR)/main.o $(OBJDIR)/save.o $(OBJDIR)/tables.o \
        $(OBJDIR)/assets.o $(OBJDIR)/gen_blob.o
OBJS  = $(OBJDIR)/sh2_crt0.o $(COBJS)
HDRS  = $(wildcard $(SRCDIR)/*.h) $(SRCDIR)/gen/assets.h

.PHONY: all clean assets check test host testwin testarms bench

all: $(DISTDIR)/$(TARGET).32x

$(DISTDIR)/$(TARGET).32x: $(OBJDIR)/$(TARGET).elf | $(DISTDIR)
	$(SHOBJC) -O binary $< $(OBJDIR)/temp.bin
	dd if=$(OBJDIR)/temp.bin of=$@ bs=512K conv=sync status=none
	python3 tools/romfix.py $@ "$(TITLE)"
	@echo "=== ROM built: $@ ($$(stat -c %s $@) bytes) ==="

$(OBJDIR)/$(TARGET).elf: $(OBJS)
	$(SHCC) $(SHLDFLAGS) $(OBJS) $(SHLIBS) -o $@
	$(SHSIZE) $@
	@grep -E '__bss_end|__bss_start' $(OBJDIR)/output.map | head -3 || true

$(OBJDIR)/m68k_crt0.bin: $(MDDIR)/m68k_crt0.s | $(OBJDIR)
	$(MDAS) $(MDASFLAGS) -o $(OBJDIR)/m68k_crt0.o $<
	$(MDLD) $(MDLDFLAGS) -o $@ $(OBJDIR)/m68k_crt0.o

$(OBJDIR)/m68k_crt1.bin: $(MDDIR)/m68k_crt1.s | $(OBJDIR)
	$(MDAS) $(MDASFLAGS) -o $(OBJDIR)/m68k_crt1.o $<
	$(MDLD) $(MDLDFLAGS) -o $@ $(OBJDIR)/m68k_crt1.o

$(OBJDIR)/sh2_crt0.o: $(SRCDIR)/sh2_crt0.s $(OBJDIR)/m68k_crt0.bin $(OBJDIR)/m68k_crt1.bin | $(OBJDIR)
	$(SHAS) $(SHASFLAGS) -I$(OBJDIR) $(SHINCPATH) $< -o $@

$(OBJDIR)/gen_blob.o: $(SRCDIR)/gen_blob.s $(SRCDIR)/gen/blob.bin | $(OBJDIR)
	$(SHAS) $(SHASFLAGS) $< -o $@

$(OBJDIR)/assets.o: $(SRCDIR)/gen/assets.c $(HDRS) | $(OBJDIR)
	$(SHCC) $(SHHWFLAGS) $(SHINCPATH) $< -o $@

$(OBJDIR)/hw.o: $(SRCDIR)/hw.c $(HDRS) | $(OBJDIR)
	$(SHCC) $(SHHWFLAGS) $(SHINCPATH) $< -o $@

$(OBJDIR)/sound.o: $(SRCDIR)/sound.c $(HDRS) | $(OBJDIR)
	$(SHCC) $(SHHWFLAGS) $(SHINCPATH) $< -o $@

$(OBJDIR)/%.o: $(SRCDIR)/%.c $(HDRS) | $(OBJDIR)
	$(SHCC) $(SHCCFLAGS) $(SHINCPATH) $< -o $@

assets:
	python3 tools/build_assets.py

$(OBJDIR) $(DISTDIR):
	mkdir -p $@

# test ROMs: player 1 wins every match at once (campaign / save tests), and
# everyone spawns with every weapon (6-button weapon groups)
testwin:
	$(MAKE) OBJDIR=obj_testwin TARGET=starfrag32x_testwin EXTRA_FLAGS=-DTESTWIN all

testarms:
	$(MAKE) OBJDIR=obj_testarms TARGET=starfrag32x_testarms EXTRA_FLAGS=-DTESTARMS all

# benchmark ROM: every frame is rendered 4 times per flip (tests/bench.py)
bench:
	$(MAKE) OBJDIR=obj_bench TARGET=starfrag32x_bench EXTRA_FLAGS=-DBENCH all

clean:
	rm -rf $(OBJDIR) obj_testwin obj_testarms obj_bench $(DISTDIR)/$(TARGET).32x $(DISTDIR)/starfrag32x_test*.32x

check: all
	python3 tests/verify_rom.py $(DISTDIR)/$(TARGET).32x $(OBJDIR)/$(TARGET).elf --title "STAR FRAG" \
	    --marker "MATCH SETUP" --marker "SUDDEN DEATH" --marker "SF32XBLB"

test: check testwin testarms
	python3 tests/run_tests.py

host:
	gcc -O1 -g -fsanitize=address,undefined -I$(SRCDIR) -Itests/host tests/host_sim.c \
	    $(SRCDIR)/game.c $(SRCDIR)/bot.c $(SRCDIR)/render.c $(SRCDIR)/hud.c $(SRCDIR)/tables.c \
	    $(SRCDIR)/gen/assets.c -o $(OBJDIR)/host_sim
