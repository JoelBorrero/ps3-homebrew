# 031's threaded test program cthreads, translated (tests/translator/generated/cthreads.c) and built with PSL1GHT
# on the PS3 thread backend (ticket 033; docs/translator.md, "On the PS3 (033)"), for the ps3-emulator lane. Its
# expected output is QEMU's (tests/translator/expected/cthreads.txt). The lane copies this folder and builds the
# copy, so the runtime and the generated C come from PS3_REPO, which tools/ps3-emulator-lane.sh sets.
#   make pkg CTHREADS_SB_REPORT=1   the owner's store-buffering package, xlat_cthreads.pkg (in a copy of this
#     folder, with PS3_REPO set, in the lanes container): instead of the committed generated C, builds
#     tests/translator/libsrc/cthreads.c with -DCTHREADS_SB_REPORT and translates it into the copy's build/gen
#     (tests/translator/sb-build.sh), and copies everything the program prints to /dev_hdd0/tmp/xlat_cthreads.txt.
#     The lane never sets it. Never commit the package.
#     The owner's is made by tools/package.sh, which gives it its version (docs/toolchain.md).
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

CTHREADS_SB_REPORT ?=
ifneq ($(strip $(CTHREADS_SB_REPORT)),)
# GEN is where sb-build.sh writes cthreads.c: under the folder make runs in, never in the repo.
GEN		:=	$(CURDIR)/$(BUILD)/gen
SBFLAGS		:=	-DXLAT_CTHREADS_FILE
else
GEN		:=	$(PS3_REPO)/tests/translator/generated
SBFLAGS		:=
endif
INCLUDES	:=	$(PS3_REPO)/translator/runtime $(GEN)

TITLE		:=	Translated cthreads (store buffering)
APPID		:=	HBKR00033
CONTENTID	:=	UP0001-$(APPID)_00-0000000000000000

# -fasm keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off).
CFLAGS		=	-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -fasm $(MACHDEP) $(SBFLAGS) $(INCLUDE)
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

.PHONY: $(BUILD) clean pkg

ifneq ($(strip $(CTHREADS_SB_REPORT)),)
$(BUILD): $(GEN)/cthreads.c
$(GEN)/cthreads.c: $(PS3_REPO)/tests/translator/libsrc/cthreads.c $(PS3_REPO)/translator/recomp.py \
		$(PS3_REPO)/tests/translator/sb-build.sh
	@echo generate cthreads.c with CTHREADS_SB_REPORT
	@bash $(PS3_REPO)/tests/translator/sb-build.sh $(GEN)
endif

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(OUTPUT).elf $(OUTPUT).self $(OUTPUT).fake.self $(OUTPUT).pkg $(OUTPUT).gnpdrm.pkg

# The package is made in the build folder, after the program: only that run of make knows what the program is made from
# (with make -j, this one could start on the package before the program is there, or keep an old package).
pkg:	$(BUILD)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile $(OUTPUT).pkg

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
