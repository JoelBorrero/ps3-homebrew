# Kart Racer, built with PSL1GHT (source tools/ps3dev-env.sh first) and Python 3.
#   make            kart.self (compiles Split-Screen's Cg shaders, apps/split/shaders, in place with cgcomp, and Kart
#                   Racer's own, shaders/)
#   make pkg        kart.pkg and kart.gnpdrm.pkg
#   make clean
# Another Makefile can include this one (tests/ps3-emulator/kart_frames does): sources are found from this file's own
# folder, and the target is named after the folder make runs in. Builds source/, the race (game/kart/src), the
# portable engine (engine/src), the PS3 video module (engine/ps3) and the PS3 pad and audio back ends and
# the audio thread (engine/ps3/extra; links -laudio). The race's headers come from game/kart/include; tests/kart is on
# the include path for the committed replay (replay1.h, replay1_hash.h).
# Built with -std=c11, never gnu11, so the mixer's floats are never contracted into fused multiply-adds; -fasm
# keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off).
# KART_REPLAY=1 (environment or make argument) builds the replay program: it plays tests/kart/replay1.h with 4
# players at 8 ticks a frame instead of reading pads, simulates the audio port, prints the race and sound hashes
# and exits at the race's end (see source/main.c). Its title is "Kart Racer Replay", with the same APPID, so installing one
# package replaces the other. Run make clean before building with another value.
# KART_RIVALS_TEST=1 builds the emulator lane's rivals test (tests/ps3-emulator/kart_rivals_frames): three races with 1,
# 2 and 3 scripted players against easy, normal and hard rivals, and one on the second track, whose hashes it prints.
# KART_PACKS_TEST=1 builds the emulator lane's packs test (tests/ps3-emulator/kart_packs_frames): it makes its own
# pack folders under /dev_hdd0/game, scans them, prints the packs, confirms the first driver for 4 players, draws a
# few frames, removes its folders and exits.
# The default pack (assets/packs/default) is built into build/default.kpk with python3 -B tools/make-pack.py and
# linked in with bin2o (default_kpk, default_kpk_size; header default_kpk.h).
#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# This file's own folder, taken before ppu_rules is included (which changes MAKEFILE_LIST).
KART_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
include $(PSL1GHT)/ppu_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# SHADERS is a list of directories containing Cg shaders (.vcg vertex, .fcg fragment)
# INCLUDES is a list of directories containing extra header files
#---------------------------------------------------------------------------------
TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
SOURCES		:=	$(KART_DIR)/source $(KART_DIR)/../../game/kart/src $(KART_DIR)/../../engine/src \
				$(KART_DIR)/../../engine/ps3 $(KART_DIR)/../../engine/ps3/extra
SHADERS		:=	$(KART_DIR)/../split/shaders $(KART_DIR)/shaders
PACK_DIR	:=	$(KART_DIR)/../../assets/packs/default
MAKE_PACK	:=	$(KART_DIR)/../../tools/make-pack.py
INCLUDES	:=	$(KART_DIR)/source $(KART_DIR)/../../game/kart/include $(KART_DIR)/../../tests/kart \
				$(KART_DIR)/../../engine/include $(KART_DIR)/../../engine/ps3 $(KART_DIR)/../../engine/ps3/extra

TITLE		:=	Kart Racer
APPID		:=	HBKR00017
CONTENTID	:=	UP0001-HBKR00017_00-0000000000000000

KART_REPLAY ?=
ifneq ($(strip $(KART_REPLAY)),)
TESTFLAGS	:=	-DKART_REPLAY=1
TITLE		:=	Kart Racer Replay
endif
KART_RIVALS_TEST ?=
ifneq ($(strip $(KART_RIVALS_TEST)),)
TESTFLAGS	:=	-DKART_REPLAY=1 -DKART_RIVALS_TEST=1
TITLE		:=	Kart Racer Rivals Test
endif
KART_PACKS_TEST ?=
ifneq ($(strip $(KART_PACKS_TEST)),)
TESTFLAGS	:=	-DKART_PACKS_TEST=1
TITLE		:=	Kart Racer Packs Test
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS		=	-std=c11 -fasm -O2 -Wall -Wextra -Werror -mcpu=cell $(MACHDEP) $(TESTFLAGS) $(INCLUDE)

LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map

#---------------------------------------------------------------------------------
# any extra libraries we wish to link with the project
#---------------------------------------------------------------------------------
LIBS	:=	-lrsx -lgcm_sys -laudio -lio -lsysutil -lrt -llv2 -lm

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
# The default pack, built from assets/packs/default into the build folder, then linked in (bin2o).
export OFILES_DATA	:=	default.kpk.o
export OFILES_SOURCES	:=	$(CFILES:.c=.o)
export OFILES	:=	$(OFILES_SHADERS) $(OFILES_DATA) $(OFILES_SOURCES)
export HFILES	:=	$(addsuffix .h,$(subst .,_,$(VPOFILES) $(FPOFILES))) default_kpk.h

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
$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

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

# The default pack: made by tools/make-pack.py (python3 -B, so no __pycache__ is written in the repo), linked in
# with bin2o, which also writes default_kpk.h.
default.kpk: $(wildcard $(PACK_DIR)/*) $(MAKE_PACK) $(KART_DIR)/../../tools/assetc.py
	@echo $(notdir $@)
	@python3 -B $(MAKE_PACK) $(PACK_DIR) $@
%.kpk.o: %.kpk
	@echo $(notdir $<)
	@$(bin2o)
default_kpk.h: default.kpk.o
	@test -f $@

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
