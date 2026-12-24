# What a translated game leaves of the PS3's memory (ticket 044; docs/translator.md, "Memory on the PS3"), for the ps3-emulator
# lane: the engine's video set up, the guest's arena with the runtime's heap, threads, the host's own blocks, and then a
# file read as apps/sdlrender/source/romfs.h reads it. The lane copies this folder and builds the copy, so the sources come from
# PS3_REPO, which tools/ps3-emulator-lane.sh sets.
# HEAP_BUDGET_REPORT=1 (environment or make argument) also prints the free memory at each step; the lane never sets it.
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------
ifeq ($(strip $(PSL1GHT)),)
$(error "Please set PSL1GHT in your environment. export PSL1GHT=<path>")
endif
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

include $(PSL1GHT)/ppu_rules

TARGET		:=	$(notdir $(CURDIR))
BUILD		:=	build
SOURCES		:=	source $(PS3_REPO)/engine/ps3

INCLUDES	:=	$(PS3_REPO)/engine/ps3 $(PS3_REPO)/translator/runtime $(PS3_REPO)/apps/sdlrender/source

TITLE		:=	Heap budget test
APPID		:=	LANEHEAPB
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

HEAP_BUDGET_REPORT ?=
ifneq ($(strip $(HEAP_BUDGET_REPORT)),)
REPORTFLAGS	:=	-DHEAP_BUDGET_REPORT
endif

# -fasm keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off).
CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm $(MACHDEP) $(REPORTFLAGS) $(INCLUDE)
LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map
LIBS		:=	-lrsx -lgcm_sys -lsysutil -lrt -llv2 -lm
LIBDIRS		:=

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(abspath $(dir)))
export DEPSDIR	:=	$(CURDIR)/$(BUILD)
export BUILDDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
export LD	:=	$(CC)
export OFILES	:=	$(CFILES:.c=.o)

export INCLUDE	:=	$(foreach dir,$(INCLUDES), -I$(abspath $(dir))) \
					$(LIBPSL1GHT_INC) \
					-I$(CURDIR)/$(BUILD)
export LIBPATHS	:=	$(LIBPSL1GHT_LIB)

.PHONY: $(BUILD) clean

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self

#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------

DEPENDS	:=	$(OFILES:.o=.d)

$(OUTPUT).self: $(OUTPUT).elf
$(OUTPUT).elf:	$(OFILES)

-include $(DEPENDS)

#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------
