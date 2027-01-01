# Builds the patched Fjordrally for the Switch (ticket 062), written for this project. The generate.sh of
# tests/switch-host/xlat_fjordrally copies it into the folder that source.sh filled and runs it there: nothing built with it is committed.
# Made as ports/capture/Makefile.
#   make          fjordrally.elf
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error DEVKITPRO is not set; build with tests/switch-host/xlat_fjordrally/generate.sh)
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

BUILD      := build
APP_TITLE  := Fjordrally
APP_AUTHOR := ps3-homebrew

TARGET     := fjordrally

# -fno-tree-vectorize: recomp.py does not translate all of the vectoriser's instructions. -ffp-contract=off: no a*b+c in one step, as
# on machines that do not have it. -Wno-...: upstream's lines are long, and not every one of its small functions is used here.
# DRIVE=-DFJ_DRIVE, for the ticket's counted races only: the computer steers for the people.
DRIVE    ?=
ARCH     := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS   := -g -std=gnu11 -Wall -Wno-misleading-indentation -Wno-unused-function -O2 -fno-tree-vectorize -ffp-contract=off -ffunction-sections $(ARCH) $(INCLUDE) \
	    -D__SWITCH__ -D_REENTRANT $(DRIVE)
ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
# sdl2.pc's Libs (switch-sdl2 2.28.5-4), then -lm.
LIBS     := -lSDL2 -lEGL -lstdc++ -lglapi -ldrm_nouveau -lnx -lpthread -lm
LIBDIRS  := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))
# Top level: run make again inside $(BUILD).

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(CURDIR)
export DEPSDIR  := $(CURDIR)/$(BUILD)
export LD       := $(CC)
export OFILES   := main.o
export INCLUDE  := -I$(CURDIR) $(foreach dir,$(LIBDIRS),-I$(dir)/include) -I$(PORTLIBS)/include/SDL2 \
		-I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf

else
# Inside $(BUILD): compile and link (the ELF is all the translator needs).
.PHONY: all

all: $(OUTPUT).elf

$(OUTPUT).elf: $(OFILES)

-include $(OFILES:.o=.d)

endif
