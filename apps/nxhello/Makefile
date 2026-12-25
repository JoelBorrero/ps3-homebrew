# Switch Hello, built with PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro (ticket 025; docs/nxhello.md).
#   make            nxhello.self (compiles the Cg shaders of apps/sprites/shaders with the SDK's cgcomp)
#   make pkg        nxhello.pkg and nxhello.gnpdrm.pkg
#   make clean
# Another Makefile can include this one (tests/switch-ps3-emulator/nxhello_frames does): sources are found from
# this file's own folder, and the target is named after the folder make runs in. First runs 024's
# tests/switch-host/xlat_nxhello/generate.sh, which builds 005's libnx hello world (tests/switch/hello) with
# devkitA64 and translates it into $(CURDIR)/build/gen/nxhello.c: always in the folder make runs in, never next to
# the sources, and never committed (newlib's build paths are in it). Then builds source/ (guest.c includes the
# runtime and the generated C), the portable engine (engine/src) and the shared PS3 video module (engine/ps3), with
# -std=c11, which translator/runtime/guest.h needs. Needs devkitPro at $(DEVKITPRO) (default /opt/devkitpro: the
# devkitpro-opt volume mounted there, next to ps3dev-opt at /opt) and stops with a message naming the volume when
# it is missing.
# NXHELLO_TEST_FRAMES=<n> (environment or make argument) builds a program that presses + from the n-th padUpdate
# (RPCS3 without a screen has no pad) and prints no frame times. It is not a dependency of the objects: run
# make clean before switching between a normal and a test build in the same folder.
#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# This file's own folder, taken before ppu_rules is included (which changes MAKEFILE_LIST).
NXHELLO_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
NXHELLO_REPO := $(abspath $(NXHELLO_DIR)/../..)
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
# GEN is where generate.sh writes nxhello.c: under the folder make runs in. translator/runtime and GEN are on the
# include path only (guest.c includes runtime.c and nxhello.c); they are never in SOURCES.
GEN		:=	$(CURDIR)/$(BUILD)/gen
SOURCES		:=	$(NXHELLO_DIR)/source $(NXHELLO_REPO)/engine/src $(NXHELLO_REPO)/engine/ps3
SHADERS		:=	$(NXHELLO_REPO)/apps/sprites/shaders
INCLUDES	:=	$(NXHELLO_DIR)/source $(NXHELLO_REPO)/engine/include $(NXHELLO_REPO)/engine/ps3 \
			$(NXHELLO_REPO)/translator/runtime $(GEN)

TITLE		:=	Switch Hello
APPID		:=	HBKR00025
CONTENTID	:=	UP0001-HBKR00025_00-0000000000000000

NXHELLO_TEST_FRAMES ?=
ifneq ($(strip $(NXHELLO_TEST_FRAMES)),)
TESTFLAGS	:=	-DNXHELLO_TEST_FRAMES=$(strip $(NXHELLO_TEST_FRAMES))
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell $(MACHDEP) $(TESTFLAGS) $(INCLUDE)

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
CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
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
$(BUILD): $(GEN)/nxhello.c
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

#---------------------------------------------------------------------------------
# The translated hello world, made again when its source or the translator changes.
$(GEN)/nxhello.c: $(NXHELLO_REPO)/tests/switch/hello/source/main.c $(NXHELLO_REPO)/translator/recomp.py \
		$(NXHELLO_REPO)/tests/switch-host/xlat_nxhello/generate.sh
	@test -x "$(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc" || { \
		echo "nxhello: no devkitA64 at $(DEVKITPRO): mount the devkitpro-opt volume at /opt/devkitpro (see docs/nxhello.md)" >&2; \
		exit 1; }
	@echo generate nxhello.c
	@mkdir -p $(GEN)
	@bash $(NXHELLO_REPO)/tests/switch-host/xlat_nxhello/generate.sh $(GEN)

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
