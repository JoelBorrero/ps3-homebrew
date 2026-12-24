# Split-Screen, built with PSL1GHT (source tools/ps3dev-env.sh first).
#   make            split.self (compiles the Cg shaders in shaders/ with the SDK's cgcomp)
#   make pkg        split.pkg and split.gnpdrm.pkg
#   make clean
# Another Makefile can include this one (tests/ps3-emulator/split_frames does): sources are found from this
# file's own folder, and the target is named after the folder make runs in. Builds source/, the portable engine
# (engine/src) and the shared PS3 video module (engine/ps3). The models are in source/models.h, written by
# models/regenerate.sh (not by this Makefile).
# SPLIT_TEST_FRAMES=<n> (environment or make argument) builds a program that stops after n frames and prints no
# timing numbers (the counter shows FRAME --.- MS). SPLIT_TEST_VIEWPORTS=<1-4> sets the starting number of
# viewports (default 4).
#---------------------------------------------------------------------------------
# Clear the implicit built in rules
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif

# This file's own folder, taken before ppu_rules is included (which changes MAKEFILE_LIST).
SPLIT_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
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
SOURCES		:=	$(SPLIT_DIR)/source $(SPLIT_DIR)/../../engine/src $(SPLIT_DIR)/../../engine/ps3
SHADERS		:=	$(SPLIT_DIR)/shaders
INCLUDES	:=	$(SPLIT_DIR)/source $(SPLIT_DIR)/../../engine/include $(SPLIT_DIR)/../../engine/ps3

TITLE		:=	Split-Screen
APPID		:=	HBKR00016
CONTENTID	:=	UP0001-HBKR00016_00-0000000000000000

SPLIT_TEST_FRAMES ?=
ifneq ($(strip $(SPLIT_TEST_FRAMES)),)
TESTFLAGS	:=	-DSPLIT_TEST_FRAMES=$(strip $(SPLIT_TEST_FRAMES))
endif
SPLIT_TEST_VIEWPORTS ?=
ifneq ($(strip $(SPLIT_TEST_VIEWPORTS)),)
TESTFLAGS	+=	-DSPLIT_TEST_VIEWPORTS=$(strip $(SPLIT_TEST_VIEWPORTS))
endif

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------

CFLAGS		=	-O2 -Wall -Wextra -Werror -mcpu=cell $(MACHDEP) $(TESTFLAGS) $(INCLUDE)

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

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
