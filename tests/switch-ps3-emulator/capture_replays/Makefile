# The replay test (ticket 053; tests/switch-host/xlat_capture_replays) built with PSL1GHT, for the switch-ps3-emulator lane.
# capture_replays.expected is the same file as xlat_capture_replays.expected. The lane copies this folder and builds the
# copy, so everything else comes from PS3_REPO, which tools/ps3-emulator-lane.sh sets; the generated C stays in the copy's
# build/gen. It needs devkitPro at /opt/devkitpro.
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
SOURCES		:=	source

DEVKITPRO	?=	/opt/devkitpro
export DEVKITPRO
# GEN is where generate.sh writes replays.c: under the folder make runs in, never in the repo.
REPLAYS		:=	$(PS3_REPO)/tests/switch-host/xlat_capture_replays
GEN		:=	$(CURDIR)/$(BUILD)/gen
INCLUDES	:=	$(GEN)

TITLE		:=	Capture the Flag replays
APPID		:=	HCTF00153
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

# -fasm keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off).
CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm $(MACHDEP) -DREPO_MAIN='"$(REPLAYS)/main.c"' $(INCLUDE)
LDFLAGS		=	$(MACHDEP) -Wl,-Map,$(notdir $@).map
LIBS		:=	-lrt -llv2
LIBDIRS		:=

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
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
	@mkdir -p $(GEN)
	@echo generate replays.c
	@bash $(REPLAYS)/generate.sh $(GEN)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self $(OUTPUT).pkg $(OUTPUT).gnpdrm.pkg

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
