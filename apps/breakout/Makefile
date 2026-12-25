# Switch Breakout, built with PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro (ticket 026; docs/breakout.md).
#   make            breakout.self (compiles the Cg shaders of apps/sprites/shaders with the SDK's cgcomp)
#   make pkg        breakout.pkg and breakout.gnpdrm.pkg
#   make clean
# Another Makefile can include this one (tests/switch-ps3-emulator/breakout_frames does): sources are found from
# this file's own folder, and the target is named after the folder make runs in. First runs 026's
# tests/switch-host/xlat_breakout/generate.sh, which copies third_party/switch-breakout into the build folder, applies
# ports/breakout/breakout.patch, builds it with devkitA64 (upstream's flags) and translates it into
# $(CURDIR)/build/gen/breakout.c: always in the folder make runs in, never next to the sources, and never committed
# (newlib's build paths are in it). Then builds source/ (guest.c includes the runtime and the generated C), the
# portable engine (engine/src), the shared PS3 video module (engine/ps3) and apps/sdlrender/source/picture.c (042), with
# -std=c11, which translator/runtime/guest.h needs. Needs devkitPro at $(DEVKITPRO) (default /opt/devkitpro: the devkitpro-opt
# volume mounted there, next to ps3dev-opt at /opt) and stops with a message naming the volume when it is missing.
# BREAKOUT_TEST_FRAMES=<n> (environment or make argument) builds a program that plays
# tests/switch-host/xlat_breakout/input.h's script instead of reading the pads (RPCS3 without a screen has no pad),
# prints the frame hashes the switch-host test prints, quits after n frames and prints no frame times. It is not a
# dependency of the objects: run make clean before switching between a normal and a test build in the same folder.
# BREAKOUT_PROFILE=1 (ticket 027; exactly 1, any other value or none is the normal build) builds the profiling build:
# the normal program plus a "breakout: profile ..." TTY line every 120 frames (time in the translated game, in the
# upload, in draw and flip; docs/assessment.md). Not a dependency of the objects either: make clean
# between a profiling and a normal build in the same folder. The test build ignores it. Its title is "Switch Breakout
# Profile", with the same APPID, so installing one package replaces the other.
#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# This file's own folder, taken before ppu_rules is included (which changes MAKEFILE_LIST).
BREAKOUT_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BREAKOUT_REPO := $(abspath $(BREAKOUT_DIR)/../..)
include $(PSL1GHT)/ppu_rules

DEVKITPRO ?= /opt/devkitpro
export DEVKITPRO

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# SHADERS is a list of directories containing Cg shaders (.vcg vertex, .fcg fragment)
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
# GEN is where generate.sh writes breakout.c (and its patched copy of the game): under the folder make runs in.
# translator/runtime, GEN and tests/switch-host/xlat_breakout (input.h, for the test build) are on the include path
# only (guest.c includes runtime.c and breakout.c); they are never in SOURCES.
GEN		:=	$(CURDIR)/$(BUILD)/gen
SOURCES		:=	$(BREAKOUT_DIR)/source $(BREAKOUT_REPO)/engine/src $(BREAKOUT_REPO)/engine/ps3
SHADERS		:=	$(BREAKOUT_REPO)/apps/sprites/shaders
# The arithmetic of frame.c is apps/sdlrender's picture.c (042), shared by file name (vpath below), never by folder.
SDLRENDER_SRC	:=	$(BREAKOUT_REPO)/apps/sdlrender/source
INCLUDES	:=	$(BREAKOUT_DIR)/source $(BREAKOUT_REPO)/engine/include $(BREAKOUT_REPO)/engine/ps3 \
			$(BREAKOUT_REPO)/translator/runtime $(GEN) $(BREAKOUT_REPO)/tests/switch-host/xlat_breakout \
			$(SDLRENDER_SRC)

TITLE		:=	Switch Breakout
APPID		:=	HBKR00026
CONTENTID	:=	UP0001-HBKR00026_00-0000000000000000

BREAKOUT_TEST_FRAMES ?=
ifneq ($(strip $(BREAKOUT_TEST_FRAMES)),)
TESTFLAGS	:=	-DBREAKOUT_TEST_FRAMES=$(strip $(BREAKOUT_TEST_FRAMES))
endif

BREAKOUT_PROFILE ?=
ifeq ($(strip $(BREAKOUT_PROFILE)),1)
PROFILEFLAGS	:=	-DBREAKOUT_PROFILE
TITLE		:=	Switch Breakout Profile
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell $(MACHDEP) $(TESTFLAGS) $(PROFILEFLAGS) $(INCLUDE)

LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:=	-lrsx -lgcm_sys -lio -lsysutil -lrt -llv2 -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:=

#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)

export VPATH	:=	$(foreach dir,$(SOURCES),$(abspath $(dir))) \
					$(foreach dir,$(SHADERS),$(abspath $(dir)))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

export BUILDDIR	:=	$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# automatically build a list of object files for our project
#---------------------------------------------------------------------------------
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c))) picture.c
VCGFILES	:=	$(foreach dir,$(SHADERS),$(notdir $(wildcard $(dir)/*.vcg)))
FCGFILES	:=	$(foreach dir,$(SHADERS),$(notdir $(wildcard $(dir)/*.fcg)))

VPOFILES	:=	$(VCGFILES:.vcg=.vpo)
FPOFILES	:=	$(FCGFILES:.fcg=.fpo)

export LD	:=	$(CC)

# Shader objects first: building each one (bin2o in the SDK's data_rules) also writes the header the C code
# includes, <name>_vpo.h or <name>_fpo.h.
export OFILES_SHADERS	:=	$(VPOFILES:=.o) $(FPOFILES:=.o)
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_SHADERS) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(VPOFILES) $(FPOFILES)))

#---------------------------------------------------------------------------------
# build a list of include paths
#---------------------------------------------------------------------------------
export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(abspath $(dir))) \
					$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)

#---------------------------------------------------------------------------------
# build a list of library paths
#---------------------------------------------------------------------------------
export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib) \
					$(LIBPSL1GHT_LIB)

export OUTPUT	:=	$(CURDIR)/$(TARGET)
.PHONY: $(BUILD) clean

#---------------------------------------------------------------------------------
$(BUILD): $(GEN)/breakout.c
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
# The translated game, made again when its source, the patch or the translator changes.
$(GEN)/breakout.c: $(wildcard $(BREAKOUT_REPO)/third_party/switch-breakout/source/*) \
		$(BREAKOUT_REPO)/ports/breakout/breakout.patch $(BREAKOUT_REPO)/translator/recomp.py \
		$(BREAKOUT_REPO)/tests/switch-host/xlat_breakout/generate.sh
	@test -x "$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc" || { \
		echo "breakout: no devkitA64 at $(DEVKITPRO): mount the devkitpro-opt volume at /opt/devkitpro (see docs/breakout.md)" >&2; \
		exit 1; }
	@echo generate breakout.c
	@mkdir -p $(GEN)
	@bash $(BREAKOUT_REPO)/tests/switch-host/xlat_breakout/generate.sh $(GEN)

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self $(OUTPUT).pkg $(OUTPUT).gnpdrm.pkg

#---------------------------------------------------------------------------------
run:
	ps3load $(OUTPUT).self

#---------------------------------------------------------------------------------
# The package is made in the build folder, after the program: only that run of make knows what the program is made from
# (with make -j, this one could start on the package before the program is there, or keep an old package).
pkg:	$(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).pkg

#---------------------------------------------------------------------------------
else

DEPENDS	:=	$(OFILES:.o=.d)

# apps/sdlrender's shared file, found by name only.
vpath picture.c $(SDLRENDER_SRC)

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES)

# The C objects include the generated shader headers, so they wait for them (make -j cannot race).
$(OFILES_SOURCES) : $(HFILES)

# A shader header is written by the rule that builds the shader's object.
%_vpo.h: %.vpo.o
	@test -f $@
%_fpo.h: %.fpo.o
	@test -f $@

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
