# The maths program (tests/switch/maths, ticket 051), translated and built with PSL1GHT, for the switch-ps3-emulator lane
# (PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh, in the lanes container with ps3dev-opt
# at /opt and the devkitpro-opt volume at /opt/devkitpro). Its expected output is xlat_maths's, which is QEMU's. The lane
# copies this folder and builds the copy, so the runtime and the generator come from PS3_REPO, which
# tools/ps3-emulator-lane.sh sets; the generated C stays in the copy's build/gen. It has no frames: the name is the lane's.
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

GEN		:=	$(CURDIR)/$(BUILD)/gen
INCLUDES	:=	$(PS3_REPO)/translator/runtime $(GEN)

# -fasm keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off).
CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm $(MACHDEP) $(INCLUDE)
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

$(BUILD): $(GEN)/maths.c

$(GEN)/maths.c:
	@mkdir -p $(GEN)
	@bash $(PS3_REPO)/tests/switch-host/xlat_maths/generate.sh $(GEN)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self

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
