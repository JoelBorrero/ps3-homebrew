# 031's cthreads built for LSE (CAS, SWP, LDADD... on bytes and halfwords too), translated
# (tests/translator/generated/cthreads_lse.c) and built with PSL1GHT on the PS3 thread backend (ticket 033;
# docs/translator.md, "On the PS3 (033)"), for the ps3-emulator lane. Its expected output is QEMU's
# (tests/translator/expected/cthreads_lse.txt). The lane copies this folder and builds the copy, so the runtime and
# the generated C come from PS3_REPO, which tools/ps3-emulator-lane.sh sets. The store-buffering package is
# xlat_cthreads' alone.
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

GEN		:=	$(PS3_REPO)/tests/translator/generated
INCLUDES	:=	$(PS3_REPO)/translator/runtime $(GEN)

TITLE		:=	Translated cthreads (LSE)
APPID		:=	HBKR0033L
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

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
